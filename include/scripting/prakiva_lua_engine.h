#pragma once
#include <stddef.h>
#include <stdint.h>

struct lua_State;
struct lua_Debug;
namespace prakiva {
constexpr size_t MAX_FUNCTIONS = 16, MAX_FUNCTION_FIELDS = 16;
enum class ScriptType { Object, Float, Int, Bool, String };
struct ScriptValue {
    ScriptType type = ScriptType::Object;
    unsigned object = 0;
    double number = 0;
    bool boolean = false;
    char text[129] = {};
};
struct ScriptField { char name[65] = {}; ScriptType type = ScriptType::Float; };
struct ScriptResult {
    bool valid = false;
    char error[129] = {};
    ScriptValue values[MAX_FUNCTION_FIELDS];
    uint32_t durationUs = 0;
};
struct ScriptBuiltin { const char *collection; const char *name; const char *signature; const char *description; int (*invoke)(lua_State *) = nullptr; };
const ScriptBuiltin *scriptBuiltins(size_t &count);
struct ScriptHost {
    void *context = nullptr;
    bool (*read)(void *, unsigned, const char *, ScriptValue &) = nullptr;
    uint64_t (*now)() = nullptr;
    void *(*resize)(void *, size_t) = nullptr;
    const char *(*readError)(void *) = nullptr;
    bool (*command)(void *, const char *, const char *, double) = nullptr;
    const char *(*action)(void *, const char *, const char *) = nullptr;
};
// Sequential owner only. Functions expose only frozen reads. Procedure mode adds
// explicit bounded command/yield callbacks; no raw host pointers or acquisition APIs enter Lua.
class LuaFunctionEngine {
public:
    explicit LuaFunctionEngine(ScriptHost host);
    ~LuaFunctionEngine();
    LuaFunctionEngine(const LuaFunctionEngine &) = delete;
    LuaFunctionEngine &operator=(const LuaFunctionEngine &) = delete;
    bool ready() const { return _vm != nullptr; }
    bool compile(unsigned slot, const char *source, char *error, size_t size);
    void beginImage();
    bool evaluate(unsigned slot, const ScriptField *fields, size_t count, ScriptResult &result);
    size_t heapBytes() const { return _heap; }
    size_t peakBytes() const { return _peak; }
    bool startProcedure(unsigned slot, char *error, size_t size);
    // 1 = yielded, 0 = completed without values, -1 = failed. Each resume is bounded.
    int resumeProcedure(uint32_t &waitMs, char *error, size_t size);
    void cancelProcedure();
private:
    lua_State *_vm = nullptr;
    ScriptHost _host;
    int _refs[MAX_FUNCTIONS];
    size_t _heap = 0, _peak = 0;
    uint64_t _cycleDeadline = 0, _deadline = 0;
    unsigned _instructions = 0, _cycleInstructions = 0;
    const ScriptField *_fields = nullptr;
    size_t _fieldCount = 0;
    ScriptResult *_result = nullptr;
    static void *allocate(void *, void *, size_t, size_t);
    static int run(lua_State *);
    static int member(lua_State *);
    static int deny(lua_State *);
    static int builtin(lua_State *);
    static void hook(lua_State *, struct lua_Debug *);
    static LuaFunctionEngine *owner(lua_State *);
    void pushObject(lua_State *, unsigned handle);
    lua_State *_thread = nullptr;
    int _threadRef = -2;
    bool _procedure = false;
    uint32_t _waitMs = 0;
    static int procedureStart(lua_State *);
    static int procedureSet(lua_State *);
    static int procedureWait(lua_State *);
    static int procedureFail(lua_State *);
    static int procedureInvoke(lua_State *);
};
}
