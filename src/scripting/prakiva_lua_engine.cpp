#include "scripting/prakiva_lua_engine.h"
#include <string.h>
#include <stdio.h>
#include <math.h>
#include <limits.h>
#ifndef LLONG_MAX
#define LLONG_MAX __LONG_LONG_MAX__
#define LLONG_MIN (-LLONG_MAX - 1LL)
#define ULLONG_MAX (LLONG_MAX * 2ULL + 1ULL)
#endif
extern "C" {
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
}

namespace prakiva {
namespace { constexpr size_t HEAP_LIMIT = 128 * 1024; constexpr int STEP = 128; }
LuaFunctionEngine *LuaFunctionEngine::owner(lua_State *L) {
    return *static_cast<LuaFunctionEngine **>(lua_getextraspace(L));
}
void *LuaFunctionEngine::allocate(void *ud, void *p, size_t oldSize, size_t size) {
    auto &self = *static_cast<LuaFunctionEngine *>(ud);
    if (!p) oldSize = 0;
    if (size > HEAP_LIMIT || self._heap - oldSize > HEAP_LIMIT - size) return nullptr;
    void *next = self._host.resize(p, size);
    if (next || !size) {
        self._heap = self._heap - oldSize + size;
        if (self._heap > self._peak) self._peak = self._heap;
    }
    return next;
}
LuaFunctionEngine::LuaFunctionEngine(ScriptHost host) : _host(host) {
    for (auto &ref : _refs) ref = LUA_NOREF;
    _vm = lua_newstate(allocate, this, 0);
    if (_vm) *static_cast<LuaFunctionEngine **>(lua_getextraspace(_vm)) = this;
}
LuaFunctionEngine::~LuaFunctionEngine() { if (_vm) lua_close(_vm); }
bool LuaFunctionEngine::compile(unsigned slot, const char *source, char *error, size_t size) {
    if (!_vm || slot >= MAX_FUNCTIONS || !source || strlen(source) > 4096) {
        snprintf(error, size, "Function source or runtime exceeds capacity"); return false;
    }
    int top = lua_gettop(_vm);
    if (luaL_loadbufferx(_vm, source, strlen(source), _host.command ? "procedure" : "function", "t") != LUA_OK) {
        snprintf(error, size, "%s", lua_tostring(_vm, -1)); lua_settop(_vm, top); return false;
    }
    // Keep compiled closures rooted in fixed stack positions rather than allocating a registry.
    if (_refs[slot] != LUA_NOREF) { lua_pop(_vm, 1); snprintf(error, size, "Slot already compiled"); return false; }
    _refs[slot] = lua_gettop(_vm);
    return true;
}
void LuaFunctionEngine::beginImage() { _cycleDeadline = _host.now() + 30000; _cycleInstructions = 0; }
int LuaFunctionEngine::deny(lua_State *L) { return luaL_error(L, "Read-only snapshot"); }
namespace {
const ScriptBuiltin BUILTINS[] = {
    {"math","abs","abs(x)","Absolute value."},
    {"math","min","min(x, ...)","Smallest of 1-64 finite numbers."},
    {"math","max","max(x, ...)","Largest of 1-64 finite numbers."},
    {"math","pi","pi","Circle constant; a numeric value, not a function."},
    {"math","sqrt","sqrt(x)","Square root; x must be nonnegative."},
    {"math","floor","floor(x)","Round downward to an integer."},
    {"math","ceil","ceil(x)","Round upward to an integer."},
    {"math","round","round(x, places)","Decimal rounding, halfway away from zero; places is -9 to 9."},
    {"math","clamp","clamp(x, lower, upper)","Limit a value to inclusive bounds; lower <= upper."},
    {"math","lerp","lerp(start, end, fraction)","Linear interpolation; fractions outside 0-1 extrapolate."},
    {"math","log","log(x)","Natural logarithm; x must be positive."},
    {"math","exp","exp(x)","Natural exponential; result must be finite."},
    {"stats","sum","sum(x, ...)","Sum of 1-64 finite numbers; no missing inputs are skipped."},
    {"stats","mean","mean(x, ...)","Arithmetic mean of 1-64 finite numbers."},
    {"stats","median","median(x, ...)","Median of 1-64 numbers; even counts average the two middle values."},
    {"stats","stddev","stddev(x, ...)","Population standard deviation; a single value returns zero."},
    {"util","random","random(minimum, maximum, seed)","Deterministic seeded inclusive integer range (signed 32-bit bounds); not cryptographic. Seed is a safe integer."},
    {"util","map","map(x, inputMin, inputMax, outputMin, outputMax)","Map a range, allowing reversed bounds and extrapolation; input bounds must differ."},
    {"util","inTimeWindow","inTimeWindow(hour, minute, startHour, startMinute, endHour, endMinute)","Daily window, including midnight crossings; inclusive start, exclusive end. Equal bounds mean empty."},
};
constexpr size_t BUILTIN_COUNT=sizeof(BUILTINS)/sizeof(BUILTINS[0]);
constexpr unsigned MATH_HANDLE=UINT32_MAX, STATS_HANDLE=UINT32_MAX-1, UTIL_HANDLE=UINT32_MAX-2;
double number(lua_State *L,int index) {
    if(lua_type(L,index)!=LUA_TNUMBER || !isfinite(lua_tonumber(L,index))) luaL_error(L,"Expected a finite number at argument %d",index);
    return lua_tonumber(L,index);
}
uint32_t mix(uint32_t x) {x^=x>>16;x*=0x7feb352du;x^=x>>15;x*=0x846ca68bu;return x^(x>>16);}
}
const ScriptBuiltin *scriptBuiltins(size_t &count) {count=BUILTIN_COUNT;return BUILTINS;}
int LuaFunctionEngine::builtin(lua_State *L) {
    const int index=static_cast<int>(lua_tointeger(L,lua_upvalueindex(1)));
    if(BUILTINS[index].invoke)return BUILTINS[index].invoke(L);
    const char *name=BUILTINS[index].name;
    const int n=lua_gettop(L);
    if(n<1 || n>64)return luaL_error(L,"Expected 1-64 numeric arguments");
    double values[64];for(int i=0;i<n;++i)values[i]=number(L,i+1);
    const double a=values[0], b=n>1?values[1]:0;double value=0;
    const bool variadic=!strcmp(name,"min") || !strcmp(name,"max") || !strcmp(BUILTINS[index].collection,"stats");
    int arity=1;
    if(!strcmp(name,"round"))arity=2;
    if(!strcmp(name,"clamp") || !strcmp(name,"lerp") || !strcmp(name,"random"))arity=3;
    if(!strcmp(name,"map"))arity=5;
    if(!strcmp(name,"inTimeWindow"))arity=6;
    if(!variadic && n!=arity)return luaL_error(L,"Wrong number of arguments for %s",name);
    if(!strcmp(name,"abs"))value=fabs(a);
    else if(!strcmp(name,"floor"))value=floor(a);
    else if(!strcmp(name,"ceil"))value=ceil(a);
    else if(!strcmp(name,"sqrt")){if(a<0)return luaL_error(L,"sqrt requires x >= 0");value=sqrt(a);}
    else if(!strcmp(name,"log")){if(a<=0)return luaL_error(L,"log requires x > 0");value=log(a);}
    else if(!strcmp(name,"exp"))value=exp(a);
    else if(!strcmp(name,"round")){if(b!=floor(b)||b < -9 || b>9)return luaL_error(L,"places must be an integer from -9 to 9");double scale=pow(10,b);value=round(a*scale)/scale;}
    else if(!strcmp(name,"clamp")){if(b>values[2])return luaL_error(L,"Invalid clamp bounds");value=fmax(b,fmin(values[2],a));}
    else if(!strcmp(name,"lerp"))value=(1-values[2])*a+values[2]*b;
    else if(!strcmp(name,"map")){if(b==values[2])return luaL_error(L,"Input bounds must differ");double input=values[2]-b,output=values[4]-values[3];if(!isfinite(input)||!isfinite(output))return luaL_error(L,"Range calculation overflow");value=values[3]+(a-b)/input*output;}
    else if(!strcmp(name,"inTimeWindow")) {
        for(int i=0;i<6;++i)if(values[i]!=floor(values[i]) || values[i]<0 || values[i]>(i%2?59:23))return luaL_error(L,"Invalid hour or minute");
        int current=int(a)*60+int(b), start=int(values[2])*60+int(values[3]), end=int(values[4])*60+int(values[5]);
        lua_pushboolean(L,start<=end?(current>=start&&current<end):(current>=start||current<end));return 1;
    } else if(!strcmp(name,"random")) {
        const double seed=values[2];
        if(a!=floor(a)||b!=floor(b)||a<INT32_MIN||b>INT32_MAX||a>b||seed!=floor(seed)||fabs(seed)>9007199254740991.0)return luaL_error(L,"Invalid random bounds or seed");
        uint64_t bits=static_cast<uint64_t>(static_cast<int64_t>(seed));
        uint32_t x=mix(static_cast<uint32_t>(bits)^mix(static_cast<uint32_t>(bits>>32))^0x9e3779b9u);
        const uint64_t span=static_cast<uint64_t>(static_cast<int64_t>(b)-static_cast<int64_t>(a))+1;
        value=a+static_cast<double>((static_cast<uint64_t>(x)*span)>>32);
    } else if(!strcmp(name,"min") || !strcmp(name,"max")) {
        value=a;for(int i=1;i<n;++i)value=!strcmp(name,"min")?fmin(value,values[i]):fmax(value,values[i]);
    } else if(!strcmp(name,"median")) {
        for(int i=1;i<n;++i){double x=values[i];int j=i;while(j>0&&values[j-1]>x){values[j]=values[j-1];--j;}values[j]=x;}
        value=n%2?values[n/2]:values[n/2-1]/2+values[n/2]/2;
    } else if(!strcmp(name,"stddev")) {
        double mean=0,m2=0;for(int i=0;i<n;++i){double d=values[i]-mean;mean+=d/(i+1);m2+=d*(values[i]-mean);if(!isfinite(mean)||!isfinite(m2))return luaL_error(L,"Statistical calculation overflow");}value=sqrt(fmax(0,m2/n));
    } else if(!strcmp(name,"sum") || !strcmp(name,"mean")) {
        for(int i=0;i<n;++i)value+=values[i]/(!strcmp(name,"mean")?n:1);
    } else return luaL_error(L,"Built-in implementation unavailable");
    if(!isfinite(value))return luaL_error(L,"Calculation produced a non-finite result");
    lua_pushnumber(L,value);return 1;
}
void LuaFunctionEngine::pushObject(lua_State *L, unsigned handle) {
    *static_cast<unsigned *>(lua_newuserdatauv(L, sizeof(unsigned), 0)) = handle;
    luaL_getmetatable(L, "prakiva.image"); lua_setmetatable(L, -2);
}
int LuaFunctionEngine::member(lua_State *L) {
    auto &self = *owner(L);
    if (self._host.now() > self._deadline || self._host.now() > self._cycleDeadline)
        return luaL_error(L, "Function time budget exceeded");
    if (lua_type(L, 2) != LUA_TSTRING) return luaL_error(L, "Snapshot fields use string keys");
    size_t keyLength=0;
    const char *key = lua_tolstring(L, 2, &keyLength);
    if(keyLength>96 || strlen(key)!=keyLength) return luaL_error(L,"Invalid snapshot key");
    const unsigned handle=*static_cast<unsigned *>(lua_touserdata(L,1));
    if(handle==0 && (!strcmp(key,"math") || !strcmp(key,"stats") || (!strcmp(key,"util") || !strcmp(key,"platform")))) {
        self.pushObject(L, !strcmp(key,"math")?MATH_HANDLE:!strcmp(key,"stats")?STATS_HANDLE:UTIL_HANDLE);return 1;
    }
    if (self._procedure && handle == UINT32_MAX-3) {
        if (!strcmp(key,"set")) {lua_pushcfunction(L,procedureSet);return 1;}
        if (!strcmp(key,"wait")) {lua_pushcfunction(L,procedureWait);return 1;}
        if (!strcmp(key,"fail")) {lua_pushcfunction(L,procedureFail);return 1;}
        if (!strcmp(key,"invoke")) {lua_pushcfunction(L,procedureInvoke);return 1;}
        return luaL_error(L,"Unknown procedure operation");
    }
    if (self._procedure && handle==0 && (!strcmp(key,"ctrl") || !strcmp(key,"procedure"))) {self.pushObject(L,UINT32_MAX-3);return 1;}
    if(handle>=UTIL_HANDLE) {
        const char *collection=handle==MATH_HANDLE?"math":handle==STATS_HANDLE?"stats":"util";
        if(handle==MATH_HANDLE && !strcmp(key,"pi")){lua_pushnumber(L,3.14159265358979323846);return 1;}
        for(size_t i=0;i<BUILTIN_COUNT;++i)if(!strcmp(collection,BUILTINS[i].collection)&&!strcmp(key,BUILTINS[i].name)) {
            lua_pushinteger(L,i);lua_pushcclosure(L,builtin,1);return 1;
        }
        return luaL_error(L,"Built-in operation unavailable: %s",key);
    }
    ScriptValue value;
    if (!self._host.read(self._host.context, *static_cast<unsigned *>(lua_touserdata(L, 1)), key, value)) {
        const char *detail=self._host.readError?self._host.readError(self._host.context):nullptr;
        if(detail&&*detail)return luaL_error(L,"%s",detail);
        return luaL_error(L, "Missing, invalid or undeclared snapshot field: %s", key);
    }
    switch (value.type) {
        case ScriptType::Object: self.pushObject(L, value.object); break;
        case ScriptType::Bool: lua_pushboolean(L, value.boolean); break;
        case ScriptType::Int: lua_pushinteger(L, static_cast<lua_Integer>(value.number)); break;
        case ScriptType::Float: lua_pushnumber(L, value.number); break;
        case ScriptType::String: lua_pushstring(L, value.text); break;
    }
    return 1;
}
void LuaFunctionEngine::hook(lua_State *L, lua_Debug *debug) {
    auto &self = *owner(L);
    if (debug->event == LUA_HOOKCOUNT) {
        self._instructions += STEP; self._cycleInstructions += STEP;
    } else {
        lua_Debug frame;
        if (lua_getstack(L, 24, &frame)) luaL_error(L, "Function call depth exceeded");
    }
    if (self._instructions >= (self._procedure ? 2048u : 10000u) || self._cycleInstructions >= 30000 ||
        self._host.now() > self._deadline || self._host.now() > self._cycleDeadline)
        luaL_error(L, "Function execution budget exceeded");
}
int LuaFunctionEngine::run(lua_State *L) {
    auto &self = *owner(L);
    luaL_newmetatable(L, "prakiva.image");
    lua_pushcfunction(L, member); lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, deny); lua_setfield(L, -2, "__newindex");
    lua_pushboolean(L, false); lua_setfield(L, -2, "__metatable"); lua_pop(L, 1);
    lua_pushvalue(L, 1);
    self.pushObject(L, 0); lua_setupvalue(L, -2, 1);
    lua_sethook(L, hook, LUA_MASKCOUNT | LUA_MASKCALL | LUA_MASKRET, STEP);
    lua_call(L, 0, 1);
    lua_sethook(L, nullptr, 0, 0);
    if (!lua_istable(L, -1) || lua_getmetatable(L, -1)) return luaL_error(L, "Return a plain table of named outputs");
    unsigned seen = 0;
    lua_pushnil(L);
    while (lua_next(L, -2)) {
        if (lua_type(L, -2) != LUA_TSTRING) return luaL_error(L, "Return fields must be named");
        size_t keyLength=0;
        const char *key = lua_tolstring(L, -2, &keyLength);
        if(keyLength>64 || strlen(key)!=keyLength) return luaL_error(L,"Invalid return key");
        int index = -1;
        for (size_t i = 0; i < self._fieldCount; ++i) if (!strcmp(key, self._fields[i].name)) index = i;
        if (index < 0) return luaL_error(L, "Undeclared return field: %s", key);
        auto &out = self._result->values[index]; out.type = self._fields[index].type;
        if (out.type == ScriptType::Bool) {
            if (!lua_isboolean(L, -1)) return luaL_error(L, "Boolean output required");
            out.boolean = lua_toboolean(L, -1);
        } else if (out.type == ScriptType::String) {
            size_t n = 0; const char *s = lua_type(L, -1) == LUA_TSTRING ? lua_tolstring(L, -1, &n) : nullptr;
            if (!s || n > 128 || strlen(s) != n) return luaL_error(L, "String output must be at most 128 bytes without NUL");
            memcpy(out.text, s, n); out.text[n] = 0;
        } else {
            if (lua_type(L, -1) != LUA_TNUMBER || !isfinite(lua_tonumber(L, -1))) return luaL_error(L, "Finite numeric output required");
            out.number = lua_tonumber(L, -1);
            if (out.type == ScriptType::Int && (floor(out.number)!=out.number || out.number < INT32_MIN || out.number > INT32_MAX))
                return luaL_error(L, "Integer output must be signed 32-bit");
        }
        seen |= 1u << index; lua_pop(L, 1);
    }
    if (seen != ((1u << self._fieldCount) - 1u)) return luaL_error(L, "Missing return field");
    return 0;
}
bool LuaFunctionEngine::evaluate(unsigned slot, const ScriptField *fields, size_t count, ScriptResult &result) {
    result = {}; uint64_t start = _host.now();
    if (!_vm || slot >= MAX_FUNCTIONS || _refs[slot] == LUA_NOREF || count == 0 || count > MAX_FUNCTION_FIELDS || start > _cycleDeadline) {
        snprintf(result.error, sizeof(result.error), "Function runtime or cycle budget unavailable"); return false;
    }
    _fields = fields; _fieldCount = count; _result = &result;
    _instructions = 0; _deadline = start + 10000;
    int top = lua_gettop(_vm);
    lua_pushcfunction(_vm, run);
    lua_pushvalue(_vm, _refs[slot]);
    int code = lua_pcall(_vm, 1, 0, 0);
    lua_sethook(_vm, nullptr, 0, 0);
    result.valid = code == LUA_OK && _host.now() <= _deadline && _host.now() <= _cycleDeadline;
    if (!result.valid) snprintf(result.error, sizeof(result.error), "%s", code == LUA_OK ? "Function deadline exceeded" : (lua_tostring(_vm, -1) ? lua_tostring(_vm, -1) : "Lua allocation failure"));
    lua_settop(_vm, top);
    // Bounded complete collection after every invocation also breaks abandoned user cycles.
    lua_gc(_vm, LUA_GCCOLLECT);
    result.durationUs = static_cast<uint32_t>(_host.now() - start);
    return result.valid;
}
int LuaFunctionEngine::procedureSet(lua_State *L) {
    auto &self=*owner(L);
    if(lua_gettop(L)!=3||lua_type(L,1)!=LUA_TSTRING||lua_type(L,2)!=LUA_TSTRING||lua_type(L,3)!=LUA_TNUMBER)return luaL_error(L,"set expects capability, channel and a numeric command");
    size_t a=0,b=0;const char *cap=luaL_checklstring(L,1,&a),*channel=luaL_checklstring(L,2,&b);
    const double value=luaL_checknumber(L,3);
    if(a>64||b>64||strlen(cap)!=a||strlen(channel)!=b||!isfinite(value)||!self._host.command||!self._host.command(self._host.context,cap,channel,value))
        return luaL_error(L,"Channel is undeclared, unavailable or rejected the command");
    return 0;
}
int LuaFunctionEngine::procedureWait(lua_State *L) {
    if(lua_gettop(L)!=1||lua_type(L,1)!=LUA_TNUMBER)return luaL_error(L,"wait expects a numeric duration in milliseconds");
    auto &self=*owner(L);lua_Integer delay=luaL_checkinteger(L,1);
    if(delay<0||delay>86400000)return luaL_error(L,"Wait must be 0-86400000 milliseconds");
    self._waitMs=static_cast<uint32_t>(delay);return lua_yield(L,0);
}
int LuaFunctionEngine::procedureFail(lua_State *L) {
    if(lua_gettop(L)!=1||lua_type(L,1)!=LUA_TSTRING)return luaL_error(L,"fail expects a reason string");
    size_t size=0;const char *message=luaL_checklstring(L,1,&size);
    if(size>128||strlen(message)!=size)return luaL_error(L,"Failure reason must be at most 128 bytes without NUL");
    return luaL_error(L,"%s",message);
}
int LuaFunctionEngine::procedureInvoke(lua_State *L) {
    if(lua_gettop(L)!=2||lua_type(L,1)!=LUA_TSTRING)return luaL_error(L,"invoke expects an endpoint ID and an argument table");
    auto &self=*owner(L);size_t length=0;const char *id=luaL_checklstring(L,1,&length);
    if(length>64||strlen(id)!=length||!lua_istable(L,2)||lua_getmetatable(L,2))return luaL_error(L,"Invoke requires an endpoint ID and a plain table of named scalar arguments");
    char json[2049];size_t used=0;
    auto append=[&](char c){if(used==sizeof(json)-1)luaL_error(L,"Endpoint arguments exceed 2048 bytes");json[used++]=c;};
    auto quoted=[&](const char *text,size_t n){if(n>128||strlen(text)!=n)luaL_error(L,"Endpoint strings must be at most 128 bytes without NUL");append('"');for(size_t i=0;i<n;++i){unsigned char c=text[i];if(c=='"'||c=='\\'){append('\\');append(char(c));}else if(c<32){char escaped[7];snprintf(escaped,sizeof(escaped),"\\u%04x",unsigned(c));for(const char *p=escaped;*p;++p)append(*p);}else append(char(c));}append('"');};
    append('{');unsigned count=0;lua_pushnil(L);
    while(lua_next(L,2)){
        if(++count>16||lua_type(L,-2)!=LUA_TSTRING)return luaL_error(L,"Endpoint arguments require at most 16 named fields");
        size_t n=0;const char *key=lua_tolstring(L,-2,&n);if(n>64)return luaL_error(L,"Endpoint argument name too long");
        if(count>1) append(',');
        quoted(key,n);append(':');
        const int type=lua_type(L,-1);
        if(type==LUA_TSTRING){const char *value=lua_tolstring(L,-1,&n);quoted(value,n);}
        else if(type==LUA_TBOOLEAN){const char *value=lua_toboolean(L,-1)?"true":"false";for(const char *p=value;*p;++p)append(*p);}
        else if(type==LUA_TNUMBER){const double value=lua_tonumber(L,-1);if(!isfinite(value))return luaL_error(L,"Endpoint arguments must be finite");char number[48];snprintf(number,sizeof(number),"%.17g",value);for(const char *p=number;*p;++p)append(*p);}
        else return luaL_error(L,"Endpoint arguments must be scalar values");
        lua_pop(L,1);
    }
    append('}');json[used]=0;const char *error=self._host.action?self._host.action(self._host.context,id,json):"ENDPOINT_ACTION_UNAVAILABLE";
    lua_pushboolean(L,!error);lua_pushstring(L,error?error:"ACCEPTED");return 2;
}
int LuaFunctionEngine::procedureStart(lua_State *L) {
    auto &self=*owner(L);const unsigned slot=static_cast<unsigned>(lua_tointeger(L,1));
    luaL_newmetatable(L,"prakiva.image");
    lua_pushcfunction(L,member);lua_setfield(L,-2,"__index");
    lua_pushcfunction(L,deny);lua_setfield(L,-2,"__newindex");
    lua_pushboolean(L,false);lua_setfield(L,-2,"__metatable");lua_pop(L,1);
    self._thread=lua_newthread(L);
    *static_cast<LuaFunctionEngine **>(lua_getextraspace(self._thread))=&self;
    self._threadRef=luaL_ref(L,LUA_REGISTRYINDEX);
    // The compiled closure is passed as argument 2, not looked up in this C stack.
    lua_pushvalue(L,2);lua_xmove(L,self._thread,1);
    self.pushObject(self._thread,0);lua_setupvalue(self._thread,-2,1);
    (void)slot;return 0;
}
bool LuaFunctionEngine::startProcedure(unsigned slot,char *error,size_t size) {
    if(!_vm||slot>=MAX_FUNCTIONS||_refs[slot]==LUA_NOREF||_thread){snprintf(error,size,"Procedure runtime unavailable");return false;}
    _procedure=true;int top=lua_gettop(_vm);lua_pushcfunction(_vm,procedureStart);lua_pushinteger(_vm,slot);lua_pushvalue(_vm,_refs[slot]);
    const int code=lua_pcall(_vm,2,0,0);
    if(code!=LUA_OK){snprintf(error,size,"%s",lua_tostring(_vm,-1)?lua_tostring(_vm,-1):"Procedure allocation failed");cancelProcedure();}
    lua_settop(_vm,top);return code==LUA_OK;
}
int LuaFunctionEngine::resumeProcedure(uint32_t &waitMs,char *error,size_t size) {
    if(!_thread){snprintf(error,size,"Procedure is not running");return -1;}
    _instructions=_cycleInstructions=0;_deadline=_cycleDeadline=_host.now()+2000;_waitMs=0;
    lua_sethook(_thread,hook,LUA_MASKCOUNT|LUA_MASKCALL|LUA_MASKRET,STEP);
    int results=0;int code=lua_resume(_thread,_vm,0,&results);lua_sethook(_thread,nullptr,0,0);
    if((code!=LUA_OK&&code!=LUA_YIELD)||_host.now()>_deadline||(code==LUA_OK&&results!=0)) {
        snprintf(error,size,"%s",code!=LUA_OK&&code!=LUA_YIELD&&lua_tostring(_thread,-1)?lua_tostring(_thread,-1):"Procedure budget exceeded or returned values");return -1;
    }
    waitMs=_waitMs;return code==LUA_YIELD?1:0;
}
void LuaFunctionEngine::cancelProcedure() {
    if(!_vm)return;
    if(_thread)lua_resetthread(_thread);
    if(_threadRef!=LUA_NOREF)luaL_unref(_vm,LUA_REGISTRYINDEX,_threadRef);
    _threadRef=LUA_NOREF;_thread=nullptr;
    lua_gc(_vm,LUA_GCCOLLECT);
}

}
