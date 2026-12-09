#pragma once
#include <ArduinoJson.h>
#include <cstddef>
#include <cstdint>
#include <new>
#include <type_traits>

namespace prakiva {
struct NativeProcedureStep {
    enum class State { Complete, Wait, Failed };
    State state;uint32_t waitMs=0;const char *error=nullptr;
    static NativeProcedureStep complete(){return {State::Complete};}
    static NativeProcedureStep wait(uint32_t ms){return {State::Wait,ms};}
    static NativeProcedureStep fail(const char *reason){return {State::Failed,0,reason};}
};
// Borrowed views must not be retained across resumes. All I/O is through the
// runtime's declared permissions/ownership; this context never acquires sensors.
class NativeProcedureContext {
public:
    using Reader=JsonVariantConst(*)(void*,const char*,const char*);
    using Writer=bool(*)(void*,const char*,const char*,double);
    using Invoker=const char*(*)(void*,const char*,const char*);
    NativeProcedureContext(void *owner,Reader reader,Writer writer,Invoker invoker,bool stopping)
        :owner_(owner),reader_(reader),writer_(writer),invoker_(invoker),stopping_(stopping){}
    JsonVariantConst read(const char *collection,const char *id)const{return reader_(owner_,collection,id);}
    JsonVariantConst clock()const{return reader_(owner_,"clock","");}
    bool set(const char *capability,const char *channel,double value)const{return writer_(owner_,capability,channel,value);}
    const char *invoke(const char *endpoint,const char *argumentsJson)const{return invoker_(owner_,endpoint,argumentsJson);}
    bool stopping()const{return stopping_;}
private:
    void *owner_;Reader reader_;Writer writer_;Invoker invoker_;bool stopping_;
};
struct NativeProcedureEntry {
    const char *id;
    size_t stateBytes;
    void (*reset)(void*);
    NativeProcedureStep (*step)(NativeProcedureContext&,void*);
    NativeProcedureStep (*cancel)(NativeProcedureContext&,void*)=nullptr;
};
// State is value-initialized per invocation. Callbacks must return promptly;
// no delay(), blocking I/O, retained JSON views, tasks or direct driver writes.
template<class State,NativeProcedureStep (*Step)(NativeProcedureContext&,State&),
         NativeProcedureStep (*Cancel)(NativeProcedureContext&,State&)=nullptr>
NativeProcedureEntry nativeProcedure(const char *id){
    static_assert(std::is_trivially_copyable<State>::value&&std::is_trivially_destructible<State>::value&&std::is_trivially_default_constructible<State>::value,"Native state must be plain data without constructors or member initializers");
    static_assert(sizeof(State)<=1024,"Native procedure state exceeds 1 KiB");
    static_assert(alignof(State)<=alignof(std::max_align_t),"Unsupported native state alignment");
    NativeProcedureEntry entry{id,sizeof(State),[](void *p){new(p) State{};},
        [](NativeProcedureContext &context,void *p){return Step(context,*static_cast<State*>(p));},
        nullptr};
    if constexpr(Cancel!=nullptr)entry.cancel=+[](NativeProcedureContext &context,void *p){return Cancel(context,*static_cast<State*>(p));};
    return entry;
}
// Registration objects must have static lifetime; duplicate IDs are rejected.
bool registerNativeProcedure(const NativeProcedureEntry &entry);
}
