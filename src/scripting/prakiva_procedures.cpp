#include "product/prakiva_hardware_contract.h"
#include "scripting/prakiva_procedures.h"
#include "scripting/prakiva_native_procedure.h"
#include "scripting/prakiva_functions.h"
#include "scripting/prakiva_lua_engine.h"
#include "core/prakiva_psram_allocator.h"
#include "core/prakiva_psram_object.h"
#include "core/prakiva_ota.h"
#include "product/prakiva_product_runtime.h"
#include "product/prakiva_actuator_dispatcher.h"
#include "product/prakiva_user_components.h"
#include "product/prakiva_resource_manager.h"
#include "core/prakiva_storage.h"
#include "core/prakiva_json.h"
#include <esp_timer.h>
#include <cmath>
#include <algorithm>
#include <cstring>
namespace prakiva {
namespace {
constexpr size_t USER_LIMIT=8,BUILTIN_LIMIT=8,LIMIT=USER_LIMIT+BUILTIN_LIMIT,TARGETS=16,HANDLES=128;
const NativeProcedureEntry *nativeEntries[BUILTIN_LIMIT]{};size_t nativeCount=0;
struct LuaPaths {char values[HANDLES][193]{};};
uint64_t nowUs(){return uint64_t(esp_timer_get_time());}
void *resize(void *p,size_t n){if(!n){heap_caps_free(p);return nullptr;}return heap_caps_realloc(p,n,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);}
struct Target {String capability,channel,component;double safe=0,completion=0;bool hasCompletion=false,cleaned=false,refresh=false;};
// Resolve a GPIO/driver alias only if an exact channel match is insufficient.
// One query is shared by all targets, rather than rescanning the product per target.
class TargetMatcher {
public:
    TargetMatcher(const char *capability,const char *channel):capability(capability),channel(channel){}
    bool matches(const Target &target) {
        if(target.capability==capability && target.channel==channel)return true;
        if(target.component.isEmpty())return false;
        if(!resolved) {
            const auto binding=productCapabilityResolver().resolve(capability,channel);
            ownership=actuatorOwnershipKey(activeProductDefinition().document.as<JsonObjectConst>(),binding.componentId.c_str());
            resolved=true;
        }
        return target.component.c_str()==ownership;
    }
private:
    const char *capability,*channel;
    std::string ownership;
    bool resolved=false;
};
struct Slot {
    String id,error,state="IDLE";
    JsonDocument definition{psramJsonAllocator()},image{psramJsonAllocator()};
    PsramObject<LuaFunctionEngine> engine;
    Target targets[TARGETS];size_t count=0;
    PsramObject<LuaPaths> luaPaths;unsigned handles=1;
    const NativeProcedureEntry *native=nullptr;void *nativeState=nullptr;
    bool builtin=false,nativeStopPending=false;uint32_t lastStepUs=0,maxStepUs=0;
    ~Slot(){if(nativeState)heap_caps_free(nativeState);}
    uint32_t invocation=0,maxRunMs=60000;
    uint64_t started=0,wake=0,deadline=0,ended=0;
    bool running=false,cleanup=false,failed=false,cancelled=false;
};
struct Runtime {PsramObject<Slot> slots[LIMIT];size_t count=0,cursor=0;};
PsramObject<Runtime> runtime,prepared;
uint32_t sequence=0;
bool listed(const Slot &s,const char *collection,const char *id){for(JsonVariantConst value:s.definition[collection].as<JsonArrayConst>())if(value==id)return true;return false;}
bool identifier(const char *id){if(!id||!*id||strlen(id)>64||!(isalpha(*id)||*id=='_'))return false;for(const char *p=id;*p;++p)if(!(isalnum(*p)||*p=='_'))return false;return true;}
bool read(void *context,unsigned handle,const char *key,ScriptValue &value){
    auto &s=*static_cast<Slot*>(context);if(handle>=s.handles||strlen(key)>64)return false;
    char path[193];snprintf(path,sizeof(path),"%s%s%s",s.luaPaths->values[handle],handle?".":"",key);
    if(strlen(s.luaPaths->values[handle])+strlen(key)+(handle?1:0)>=sizeof(path))return false;
    const char *prefix=s.luaPaths->values[handle];
    if(!strcmp(prefix,"sensors")&&!listed(s,"sensor_dependencies",key))return false;
    if(!strcmp(prefix,"functions")&&!listed(s,"dependencies",key))return false;
    if((!strcmp(prefix,"resources")||!strcmp(prefix,"status.endpoints"))&&!listed(s,"resource_dependencies",key)&&!listed(s,"endpoint_actions",key))return false;
    if(!strcmp(prefix,"actuators")&&!listed(s,"actuator_dependencies",key))return false;
    JsonVariantConst current=s.image.as<JsonVariantConst>();char parts[193];strlcpy(parts,path,sizeof(parts));char *part=parts;
    while(part){char *next=strchr(part,'.');if(next)*next++=0;current=current[part];part=next;}
    if(current.isNull()||current.isUnbound())return false;
    if(current.is<JsonObjectConst>()){
        for(unsigned i=1;i<s.handles;++i)if(!strcmp(s.luaPaths->values[i],path)){value.type=ScriptType::Object;value.object=i;return true;}
        if(s.handles==HANDLES)return false;
        strlcpy(s.luaPaths->values[s.handles],path,sizeof(s.luaPaths->values[0]));value.type=ScriptType::Object;value.object=s.handles++;return true;
    }
    if(current.is<bool>()){value.type=ScriptType::Bool;value.boolean=current.as<bool>();return true;}
    if(current.is<double>()){value.type=ScriptType::Float;value.number=current.as<double>();return std::isfinite(value.number);}
    if(current.is<const char*>()){const char *text=current.as<const char*>();if(strlen(text)>128)return false;value.type=ScriptType::String;strlcpy(value.text,text,sizeof(value.text));return true;}
    return false;
}
bool write(void *context,const char *cap,const char *channel,double value){
    if(!cap||!channel||!std::isfinite(value))return false;
    auto &s=*static_cast<Slot*>(context);
    for(size_t i=0;i<s.count;++i)if(s.targets[i].capability==cap&&s.targets[i].channel==channel){
        auto resolved=productCapabilityResolver().resolve(cap,channel);NumericValue command;command.valueType=ValueType::Float64;char text[64];snprintf(text,sizeof(text),"%.17g",value);command.numericValue=text;
        return dispatchActuatorCommand(resolved,command,s.invocation);
    }
    return false;
}
const char *invoke(void *context,const char *id,const char *text){
    if(!id||!text)return "INVALID_ARGUMENTS";
    auto &s=*static_cast<Slot*>(context);if(!listed(s,"endpoint_actions",id))return "UNDECLARED_ENDPOINT_ACTION";
    JsonDocument args{psramJsonAllocator()};if(strlen(text)>2048||deserializeJson(args,text,DeserializationOption::NestingLimit(2))||!args.is<JsonObject>())return "INVALID_ARGUMENTS";
    uint32_t sequence=0;return resourceManager.submitCommand(id,JsonVariantConst(),sequence,args.as<JsonVariantConst>());
}
void finish(Slot &s,bool failed,bool cancelled,const char *error){
    if(s.engine)s.engine->cancelProcedure();
    s.nativeStopPending=s.native&&(failed||cancelled)&&s.native->cancel;s.cleanup=true;s.failed=failed;s.cancelled=cancelled;s.error=error;s.state=failed?"SAFE_PENDING":cancelled?"CANCELLING":"COMPLETING";s.wake=0;
    for(size_t i=0;i<s.count;++i)s.targets[i].cleaned=false;
}
JsonVariantConst nativeRead(void *owner,const char *collection,const char *id){
    auto &s=*static_cast<Slot*>(owner);if(!collection||!id)return JsonVariantConst();
    if(!strcmp(collection,"clock"))return s.image["clock"].as<JsonVariantConst>();
    const char *list=!strcmp(collection,"sensors")?"sensor_dependencies":!strcmp(collection,"functions")?"dependencies":!strcmp(collection,"actuators")?"actuator_dependencies":(!strcmp(collection,"resources")||!strcmp(collection,"status.endpoints"))?"resource_dependencies":nullptr;
    if(!list||(!listed(s,list,id)&&!((!strcmp(list,"resource_dependencies"))&&listed(s,"endpoint_actions",id))))return JsonVariantConst();
    return !strcmp(collection,"status.endpoints")?s.image["status"]["endpoints"][id].as<JsonVariantConst>():s.image[collection][id].as<JsonVariantConst>();
}
NativeProcedureStep stepNative(Slot &s,bool cancel){
    NativeProcedureContext context(&s,nativeRead,write,invoke,cancel);const uint64_t before=nowUs();
    const auto result=cancel?s.native->cancel(context,s.nativeState):s.native->step(context,s.nativeState);
    const uint64_t elapsed=nowUs()-before;s.lastStepUs=uint32_t(std::min<uint64_t>(elapsed,UINT32_MAX));s.maxStepUs=std::max(s.maxStepUs,s.lastStepUs);
    if(elapsed>2000)return NativeProcedureStep::fail("Native callback exceeded 2 ms; callbacks must be nonblocking");
    if(result.state==NativeProcedureStep::State::Wait&&result.waitMs>86400000)return NativeProcedureStep::fail("Invalid native wait duration");
    return result;
}
bool cleanup(Slot &s){
    if(s.nativeStopPending){
        if(!copyScriptImage(s.image))return false;
        const auto result=stepNative(s,true);
        if(result.state!=NativeProcedureStep::State::Complete){
            if(result.state==NativeProcedureStep::State::Wait)s.wake=nowUs()+uint64_t(result.waitMs)*1000;
            if(result.state==NativeProcedureStep::State::Failed)s.error=result.error?result.error:"Native cancellation failed; ownership retained";
            return false;
        }
        s.nativeStopPending=false;
    }
    bool done=true;
    for(size_t i=0;i<s.count;++i){auto &target=s.targets[i];if(target.cleaned)continue;
        if(!s.failed&&!s.cancelled&&!target.hasCompletion){target.cleaned=true;continue;}
        target.cleaned=write(&s,target.capability.c_str(),target.channel.c_str(),s.failed||s.cancelled?target.safe:target.completion);
        if(!target.cleaned){done=false;if(s.error.isEmpty())s.error="Waiting for destination to accept cleanup; ownership retained";}
    }
    if(done){if(!s.failed)s.error="";s.ended=nowUs();s.running=s.cleanup=false;s.state=s.failed?"FAILED":s.cancelled?"CANCELLED":"COMPLETED";for(size_t i=0;i<s.count;++i)s.targets[i].refresh=true;}
    return done;
}
}
bool registerNativeProcedure(const NativeProcedureEntry &entry){
    if(!identifier(entry.id)||!entry.reset||!entry.step||entry.stateBytes<1||entry.stateBytes>1024)return false;
    for(size_t i=0;i<nativeCount;++i)if(!strcmp(nativeEntries[i]->id,entry.id))return nativeEntries[i]==&entry;
    if(nativeCount>=BUILTIN_LIMIT)return false;
    nativeEntries[nativeCount++]=&entry;return true;
}
bool beginProcedures(String &error){String text,code;uint32_t timestamp=0;JsonDocument config{psramJsonAllocator()};if(!loadConfigurationJson(text,timestamp,code,error)){if(code!="CONFIGURATION_NOT_FOUND")return false;text="{}";error="";}if(parseConfigurationJson(config,text)){error="Invalid procedure configuration";return false;}if(!prepareProcedures(config.as<JsonObjectConst>(),error))return false;commitPreparedProcedures();return true;}
bool proceduresBusy(){if(runtime)for(size_t i=0;i<runtime->count;++i)if(runtime->slots[i]->running)return true;return false;}
bool procedureRunning(const char *id){if(runtime)for(size_t i=0;i<runtime->count;++i)if(runtime->slots[i]->id==id)return runtime->slots[i]->running;return false;}
bool procedureCommandAllowed(const char *cap,const char *channel,uint32_t owner){
    if(!runtime || !proceduresBusy())return owner==0;
    TargetMatcher query(cap,channel);
    for(size_t i=0;i<runtime->count;++i){
        const auto &slot=*runtime->slots[i];
        if(!slot.running)continue;
        for(size_t j=0;j<slot.count;++j)
            if(query.matches(slot.targets[j]))return owner!=0 && slot.invocation==owner;
    }
    return owner==0;
}
bool procedureNeedsRefresh(const char *cap,const char *channel){
    if(!runtime)return false;
    TargetMatcher query(cap,channel);
    for(size_t i=0;i<runtime->count;++i){
        const auto &slot=*runtime->slots[i];
        for(size_t j=0;j<slot.count;++j)
            if(slot.targets[j].refresh && query.matches(slot.targets[j]))return true;
    }
    return false;
}
void procedureCommandAccepted(const char *cap,const char *channel,uint32_t owner){
    if(owner || !runtime)return;
    TargetMatcher query(cap,channel);
    for(size_t i=0;i<runtime->count;++i){
        auto &slot=*runtime->slots[i];
        for(size_t j=0;j<slot.count;++j)
            if(slot.targets[j].refresh && query.matches(slot.targets[j]))slot.targets[j].refresh=false;
    }
}
void discardPreparedProcedures(){prepared.reset();}
void commitPreparedProcedures(){runtime=std::move(prepared);}
bool prepareProcedures(JsonObjectConst configuration,String &error){
    prepared.reset();if(proceduresBusy()){error="Cancel running procedures before applying configuration";return false;}
    JsonVariantConst declarations=configuration["procedures"];
    if(!declarations.isUnbound()&&!declarations.is<JsonObjectConst>()){error="procedures must be an object";return false;}
    if(declarations.size()>USER_LIMIT){error="Maximum eight user procedures";return false;}
    JsonDocument product{psramJsonAllocator()};if(!prepareUserComponentSpecification(configuration,product,error))return false;
    JsonVariantConst builtins=product["procedures"];
    if(!builtins.isUnbound()&&(!builtins.is<JsonObjectConst>()||builtins.size()>BUILTIN_LIMIT)){error="Invalid product procedure catalogue";return false;}
    for(JsonPairConst user:declarations.as<JsonObjectConst>())if(!builtins[user.key().c_str()].isUnbound()){error="Built-in procedures cannot be overridden";return false;}
    if(declarations.size()+builtins.size()==0)return true;
    auto candidate=makePsramObject<Runtime>();if(!candidate){error="Procedure PSRAM unavailable";return false;}
    for(unsigned origin=0;origin<2;++origin)for(JsonPairConst declaration:(origin?declarations:builtins).as<JsonObjectConst>()){
        auto slot=makePsramObject<Slot>();if(!slot){error="Procedure slot PSRAM unavailable";return false;}candidate->slots[candidate->count++]=std::move(slot);auto &s=*candidate->slots[candidate->count-1];s.id=declaration.key().c_str();s.builtin=origin==0;JsonObjectConst d=declaration.value();
        const bool native=d["implementation"]=="native";
        if(!s.builtin&&(!d["implementation"].isUnbound()||!d["entry_point"].isUnbound())){error="User procedures must use Lua source";return false;}
        if(s.builtin&&!native){error="Product procedures require a native implementation";return false;}
        if(declaration.key().size()!=s.id.length()||!identifier(s.id.c_str())||!d||(!native&&(!d["source"].is<const char*>()||d["source"].as<JsonString>().size()!=strlen(d["source"].as<const char*>())||strlen(d["source"].as<const char*>())==0||strlen(d["source"].as<const char*>())>4096))||!d["channels"].is<JsonArrayConst>()||d["channels"].size()>TARGETS){error="Invalid procedure source or channels";return false;}
        for(JsonPairConst field:d){const char *key=field.key().c_str();if(strcmp(key,"source")&&strcmp(key,"channels")&&strcmp(key,"max_run_ms")&&strcmp(key,"dependencies")&&strcmp(key,"sensor_dependencies")&&strcmp(key,"resource_dependencies")&&strcmp(key,"actuator_dependencies")&&strcmp(key,"endpoint_actions")&&strcmp(key,"implementation")&&strcmp(key,"entry_point")){error="Unknown procedure setting";return false;}}
        if(!d["endpoint_actions"].isUnbound()&&(!d["endpoint_actions"].is<JsonArrayConst>()||d["endpoint_actions"].size()>24)){error="Invalid endpoint actions";return false;}
        for(JsonVariantConst action:d["endpoint_actions"].as<JsonArrayConst>()){
            const char *id=action.is<const char*>()?action.as<const char*>():"";
            if(!identifier(id)||action.as<JsonString>().size()!=strlen(id)||configuration["user_resources"][id]["direction"]!="out"){error="Procedure actions require declared OUT endpoints";return false;}
            for(JsonPairConst binding:configuration["remote_actuators"].as<JsonObjectConst>())if(binding.value()["resource_id"]==id){error="Command an actuator's channel instead of invoking its destination endpoint directly";return false;}
        }
        if(!d["max_run_ms"].is<uint32_t>()||d["max_run_ms"].as<uint32_t>()<1||d["max_run_ms"].as<uint32_t>()>86400000){error="Procedure max_run_ms must be 1-86400000";return false;}s.maxRunMs=d["max_run_ms"];
        for(const char *collection:{"dependencies","sensor_dependencies","resource_dependencies","actuator_dependencies"}){
            if(!d[collection].is<JsonArrayConst>()||d[collection].size()>24){error="Procedure dependency lists are required";return false;}
            for(JsonVariantConst dependency:d[collection].as<JsonArrayConst>()){
                const char *id=dependency.is<const char*>()?dependency.as<const char*>():"";bool exists=false;
                if(!strcmp(collection,"dependencies"))exists=configuration["functions"][id].is<JsonObjectConst>();
                else if(!strcmp(collection,"resource_dependencies"))exists=configuration["user_resources"][id].is<JsonObjectConst>();
                else for(JsonObjectConst c:product["components"].as<JsonArrayConst>())if(c["id"]==id)exists=!strcmp(collection,"sensor_dependencies")?c["component_type"]=="sensor":c["component_type"]!="sensor";
                if(!identifier(id)||dependency.as<JsonString>().size()!=strlen(id)||!exists){error="Procedure uses an unknown dependency";return false;}
            }
        }
        for(JsonObjectConst target:d["channels"].as<JsonArrayConst>()){
            for(const char *key:{"capability_id","channel_id"})if(!target[key].is<const char*>()||target[key].as<JsonString>().size()!=strlen(target[key].as<const char*>())||!identifier(target[key].as<const char*>())){error="Invalid procedure channel identifier";return false;}
            auto &t=s.targets[s.count++];t.capability=target["capability_id"]|"";t.channel=target["channel_id"]|"";
            for(JsonPairConst field:target){const char *key=field.key().c_str();if(strcmp(key,"capability_id")&&strcmp(key,"channel_id")&&strcmp(key,"safe_value")&&strcmp(key,"completion_value")){error="Unknown procedure channel setting";return false;}}
            bool found=false;for(JsonObjectConst capability:product["capabilities"].as<JsonArrayConst>())if(capability["id"]==t.capability&&capability["kind"]=="actuator")for(JsonObjectConst channel:capability["channels"].as<JsonArrayConst>())if(channel["id"]==t.channel&&channel["command"]=="state"){found=true;t.component=actuatorOwnershipKey(product.as<JsonObjectConst>(),channel["binding"]["component_id"]|"").c_str();}
            if(!found||t.component.isEmpty()||!target["safe_value"].is<double>()||target["safe_value"].is<bool>()){error="Procedure channels require a state destination and normalized safe value";return false;}
            t.safe=target["safe_value"];t.hasCompletion=!target["completion_value"].isUnbound();t.completion=target["completion_value"]|0.0;
            if(!std::isfinite(t.safe)||t.safe<0||t.safe>1||(t.hasCompletion&&(!target["completion_value"].is<double>()||target["completion_value"].is<bool>()||!std::isfinite(t.completion)||t.completion<0||t.completion>1))){error="Procedure completion/safe values must be finite 0-1 floats";return false;}
            for(size_t j=0;j+1<s.count;++j)if(s.targets[j].component==t.component){error="Duplicate procedure channel or driver alias";return false;}
        }
        if(!s.definition.set(d)){error="Procedure declaration allocation failed";return false;}
        if(native){
            if(!d["source"].isUnbound()||!d["entry_point"].is<const char*>()||d["entry_point"].as<JsonString>().size()!=strlen(d["entry_point"].as<const char*>())){error="Invalid native entry point";return false;}
            for(size_t i=0;i<nativeCount;++i)if(d["entry_point"]==nativeEntries[i]->id)s.native=nativeEntries[i];
            if(!s.native){error=String("Unregistered native procedure: ")+s.id;return false;}
            s.nativeState=heap_caps_malloc(s.native->stateBytes,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
            if(!s.nativeState){error="Native state PSRAM unavailable";return false;}
            continue;
        }
        s.luaPaths=makePsramObject<LuaPaths>();if(!s.luaPaths){error="Lua handle PSRAM unavailable";return false;}
        ScriptHost host;host.context=&s;host.read=read;host.now=nowUs;host.resize=resize;host.command=write;host.action=invoke;
        s.engine=makePsramObject<LuaFunctionEngine>(host);char detail[129]={};
        if(!s.engine||!s.engine->ready()){error="Procedure VM allocation failed";return false;}
        if(!s.engine->compile(0,d["source"],detail,sizeof(detail))){error=s.id+": "+detail;return false;}
    }
    prepared=std::move(candidate);return true;
}
const char *startProcedure(const char *id,uint32_t &invocation){
    if(otaInterlockPhase()!=OtaInterlockPhase::Normal)return "OTA_BUSY";
    if(pendingConfigurationReboot())return "REBOOT_REQUIRED";
    if(!runtime)return "PROCEDURE_NOT_FOUND";
    unsigned running=0;for(size_t i=0;i<runtime->count;++i)if(runtime->slots[i]->running)++running;
    for(size_t i=0;i<runtime->count;++i){auto &s=*runtime->slots[i];if(s.id!=id)continue;
        if(s.running||running>=4)return "PROCEDURE_BUSY";
        for(size_t j=0;j<s.count;++j){const auto resolved=productCapabilityResolver().resolve(s.targets[j].capability.c_str(),s.targets[j].channel.c_str());if(!resolved.isOperational())return "CHANNEL_UNAVAILABLE";if(!procedureCommandAllowed(s.targets[j].capability.c_str(),s.targets[j].channel.c_str(),0))return "CHANNEL_BUSY";}
        if(sequence==UINT32_MAX)return "INVOCATION_EXHAUSTED";
        if(!copyScriptImage(s.image))return "SNAPSHOT_UNAVAILABLE";
        if(s.native)s.native->reset(s.nativeState);
        else {char error[129];if(!s.engine->startProcedure(0,error,sizeof(error))){s.error=error;s.state="FAILED";return "PROCEDURE_START_FAILED";}}
        s.invocation=++sequence;s.running=true;s.cleanup=s.failed=s.cancelled=false;s.error="";s.state="RUNNING";s.started=nowUs();s.ended=0;s.deadline=s.started+uint64_t(s.maxRunMs)*1000;s.wake=0;
        invocation=s.invocation;return nullptr;
    }
    return "PROCEDURE_NOT_FOUND";
}
bool cancelProcedure(const char *id){if(runtime)for(size_t i=0;i<runtime->count;++i){auto &s=*runtime->slots[i];if(s.id==id&&s.running){if(s.cleanup&&(s.failed||s.cancelled)){s.wake=0;return true;}finish(s,false,true,"");return true;}}return false;}
void updateProcedures(){
    if(!runtime)return;
    const uint64_t budget=nowUs()+6000;
    for(size_t visited=0;visited<runtime->count&&nowUs()<budget;++visited){const size_t i=runtime->cursor;runtime->cursor=(runtime->cursor+1)%runtime->count;auto &s=*runtime->slots[i];if(!s.running)continue;
        if(!s.cleanup&&(otaInterlockPhase()!=OtaInterlockPhase::Normal||nowUs()>=s.deadline)){finish(s,true,false,"Procedure timeout or OTA interlock");}
        if(nowUs()<s.wake)continue;
        if(s.cleanup){if(!cleanup(s))s.wake=std::max(s.wake,nowUs()+100000);continue;}
        if(otaInterlockPhase()!=OtaInterlockPhase::Normal||nowUs()>=s.deadline){finish(s,true,false,"Procedure timeout or OTA interlock");continue;}
        if(!copyScriptImage(s.image)){finish(s,true,false,"Snapshot unavailable");continue;}
        if(s.native){
            const auto result=stepNative(s,false);
            if(result.state==NativeProcedureStep::State::Failed)finish(s,true,false,result.error?result.error:"Native procedure failed");
            else if(result.state==NativeProcedureStep::State::Complete)finish(s,false,false,"");
            else {s.wake=nowUs()+uint64_t(result.waitMs)*1000;s.state="WAITING";}
            continue;
        }
        uint32_t wait=0;char error[129];const int result=s.engine->resumeProcedure(wait,error,sizeof(error));
        if(result<0)finish(s,true,false,error);else if(result==0)finish(s,false,false,"");else {s.wake=nowUs()+uint64_t(wait)*1000;s.state="WAITING";}
    }
}
void appendProcedures(JsonObject data){
    data["reboot_required"]=pendingConfigurationReboot();data["max_instances"]=LIMIT;data["max_user_instances"]=USER_LIMIT;data["max_builtin_instances"]=BUILTIN_LIMIT;data["max_running"]=4;JsonArray list=data["procedures"].to<JsonArray>();
    if(runtime)for(size_t i=0;i<runtime->count;++i){auto &s=*runtime->slots[i];JsonObject row=list.add<JsonObject>();row["id"]=s.id;row["state"]=s.state;row["running"]=s.running;row["invocation_id"]=s.invocation;row["last_error"]=s.error;row["elapsed_ms"]=s.invocation?((s.ended?s.ended:nowUs())-s.started)/1000:0;row["implementation"]=s.native?"native":"lua";row["builtin"]=s.builtin;row["heap_bytes"]=s.engine?s.engine->heapBytes():0;row["native_state_bytes"]=s.native?s.native->stateBytes:0;row["last_step_us"]=s.lastStepUs;row["max_step_us"]=s.maxStepUs;}
}
}
