#include "scripting/prakiva_functions.h"
#include "scripting/prakiva_events.h"
#include "core/prakiva_json.h"
#include "product/prakiva_user_components.h"
#include "scripting/prakiva_lua_engine.h"
#include "scripting/prakiva_process_image.h"
#include "core/prakiva_psram_allocator.h"
#include "core/prakiva_cycle_settings.h"
#include "core/prakiva_calibration_service.h"
#include "core/prakiva_storage.h"
#include "product/prakiva_product_runtime.h"
#include "product/prakiva_resource_manager.h"
#include "components/core/prakiva_actuator_driver.h"
#include <esp_heap_caps.h>
#include <esp_timer.h>
#include <math.h>
#include <memory>
#include <new>
#include <algorithm>

namespace prakiva {
namespace {
const char *sourceFunction(JsonVariantConst binding) {
    const char *id=binding["resource_id"] | "";
    return !strncmp(id,"function:",9)?id+9:"";
}
String snapshotNumber(double value) {char text[48];snprintf(text,sizeof(text),"%.12g",value);return String(text);}
bool identifier(const char *id) {
    if (!id || !*id || strlen(id)>64 || !(isalpha(*id) || *id=='_')) return false;
    for (const char *s=id; *s; ++s) if (!(isalnum(*s) || *s=='_')) return false;
    return true;
}
bool typeOf(const char *name, ScriptType &type) {
    if (!strcmp(name,"float")) type=ScriptType::Float;
    else if (!strcmp(name,"int")) type=ScriptType::Int;
    else if (!strcmp(name,"bool")) type=ScriptType::Bool;
    else if (!strcmp(name,"string")) type=ScriptType::String;
    else return false;
    return true;
}
struct Definition {
    String id;
    ScriptField fields[MAX_FUNCTION_FIELDS];
    size_t count=0;
    bool required=false, valid=false, evaluated=false;
    String error;
    uint32_t duration=0;
    uint64_t lastSuccessImage=0;
    uint32_t lastSuccessTimestamp=0;
};
struct Runtime {
    EventRuntime events;
    static void *operator new(size_t size,const std::nothrow_t &) noexcept {
        return heap_caps_malloc(size,psramFound()?MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT:MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
    }
    static void operator delete(void *ptr) noexcept {heap_caps_free(ptr);}
    JsonDocument config{psramJsonAllocator()}, image{psramJsonAllocator()};
    JsonDocument localValues{psramJsonAllocator()};
    JsonDocument endpointValues{psramJsonAllocator()}, endpointTimes{psramJsonAllocator()}, endpointStatus{psramJsonAllocator()}, endpointSamples{psramJsonAllocator()};
    SensorSnapshot controlSnapshot;
    uint64_t capturedAtMs=0;
    String sampleId;
    JsonDocument lastSuccessfulValues{psramJsonAllocator()};
    JsonDocument eventCycleState{psramJsonAllocator()};
    JsonDocument debugNextEventState{psramJsonAllocator()};
    bool hasDebugEventEvaluation=false;
    JsonObject debugReads;
    char lookupError[256]={};
    JsonVariantConst handles[256];
    uint8_t scopes[256]{};
    unsigned parents[256]{};
    char keys[256][97]{};
    unsigned handleCount=0, active=0;
    Definition definitions[MAX_FUNCTIONS];
    unsigned order[MAX_FUNCTIONS];
    size_t count=0, ordered=0;
    uint64_t imageId=0;
    bool hasCycle=false;
    std::unique_ptr<LuaFunctionEngine> engine;
    int find(const char *id) const {
        for(size_t i=0;i<count;++i) if(definitions[i].id==id) return i;
        return -1;
    }
    bool listed(const char *kind,const char *id) const {
        for(JsonVariantConst v:config["functions"][definitions[active].id][kind].as<JsonArrayConst>())
            if(v.is<const char *>() && !strcmp(v.as<const char *>(),id)) return true;
        return false;
    }
};
std::unique_ptr<Runtime> runtime;
std::unique_ptr<Runtime> preparedRuntime;
std::unique_ptr<Runtime> debugRuntime;
uint64_t controlImageSequence=0;
void *resize(void *ptr,size_t bytes) {
    if(!bytes) { heap_caps_free(ptr); return nullptr; }
    return heap_caps_realloc(ptr,bytes,psramFound()?MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT:MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
}
bool lookupFailure(Runtime &r,unsigned handle,const char *key,const char *reason) {
    char path[193];strlcpy(path,key,sizeof(path));
    for(unsigned depth=0;handle&&handle<r.handleCount&&depth<8;++depth){char next[193];snprintf(next,sizeof(next),"%.96s.%.94s",r.keys[handle],path);strlcpy(path,next,sizeof(path));handle=r.parents[handle];}
    snprintf(r.lookupError,sizeof(r.lookupError),"%s: %s",reason,path);return false;
}
bool read(void *context,unsigned handle,const char *key,ScriptValue &out) {
    auto &r=*static_cast<Runtime *>(context);
    r.lookupError[0]=0;
    if(handle>=r.handleCount) return false;
    JsonVariantConst parent=r.handles[handle];
    // raw_value is observer metadata in debug responses, not a new Lua input.
    if(handle&&r.parents[handle]<r.handleCount&&r.scopes[r.parents[handle]]==1&&!strcmp(key,"raw_value"))return lookupFailure(r,handle,key,"Unavailable snapshot field");
    if((r.scopes[handle]==3||r.scopes[handle]==6) && !snapshotEndpointAccess(r.scopes[handle],key,r.listed("resource_dependencies",key)))return lookupFailure(r,handle,key,"Undeclared endpoint dependency");
    if(r.scopes[handle]==1 && (r.config["sensor_units"][key].isUnbound() || !r.listed("sensor_dependencies",key)))return lookupFailure(r,handle,key,"Unknown or undeclared sensor dependency");
    if(r.scopes[handle]==4 && (r.config["actuator_ids"][key].isUnbound() || !r.listed("actuator_dependencies",key)))return lookupFailure(r,handle,key,"Unknown or undeclared actuator dependency");
    if(r.scopes[handle]==2 && !r.listed("dependencies",key))return lookupFailure(r,handle,key,"Undeclared function dependency");
    JsonVariantConst value=parent[key];
    if(value.isNull() || value.isUnbound())return lookupFailure(r,handle,key,"Unavailable snapshot field");
    if(!r.debugReads.isNull()&&!value.is<JsonObjectConst>()){
        String path=key;
        for(unsigned depth=0,h=handle;h&&h<r.handleCount&&depth<8;++depth){path=String(r.keys[h])+"."+path;h=r.parents[h];}
        r.debugReads[path].set(value);
    }
    if(value.is<JsonObjectConst>()) {
        for(unsigned i=1;i<r.handleCount;++i) if(r.parents[i]==handle && !strcmp(r.keys[i],key)) {
            out.type=ScriptType::Object;out.object=i;return true;
        }
        if(r.handleCount==256) return false;
        out.type=ScriptType::Object;out.object=r.handleCount;
        r.parents[r.handleCount]=handle;strlcpy(r.keys[r.handleCount],key,sizeof(r.keys[0]));
        r.scopes[r.handleCount]=snapshotChildScope(handle,r.scopes[handle],key);
        r.handles[r.handleCount++]=value;return true;
    }
    if(value.is<bool>()) {out.type=ScriptType::Bool;out.boolean=value.as<bool>();return true;}
    if(value.is<double>()) {out.type=ScriptType::Float;out.number=value.as<double>();return isfinite(out.number);}
    if(value.is<const char *>() && strlen(value.as<const char *>())<=128) {
        out.type=ScriptType::String;strlcpy(out.text,value.as<const char *>(),sizeof(out.text));return true;
    }
    return false;
}
bool visit(Runtime &r,unsigned index,uint8_t *marks,String &error) {
    if(marks[index]==1) {error="Function/sensor dependency cycle";return false;}
    if(marks[index]==2) return true;
    marks[index]=1;
    JsonObjectConst d=r.config["functions"][r.definitions[index].id];
    for(const char *kind:{"dependencies","sensor_dependencies"}) {
        JsonVariantConst raw=d[kind];
        if(!raw.isUnbound() && !raw.is<JsonArrayConst>()) {error="Dependencies must be arrays";return false;}
        if(raw.size()>24) {error="Too many dependencies";return false;}
        for(JsonVariantConst dep:raw.as<JsonArrayConst>()) {
            if(!dep.is<const char *>()) {error="Dependency IDs must be strings";return false;}
            const char *id=dep.as<const char *>();
            const char *functionId=id;
            if(!strcmp(kind,"sensor_dependencies")) {
                if(r.config["sensor_units"][id].isUnbound()) {error=String("Unknown sensor dependency: ")+id;return false;}
                functionId=sourceFunction(r.config["sensor_sources"][id]);
                if(!*functionId) continue;
            }
            int target=r.find(functionId);
            if(target<0) {error=String("Unknown function dependency: ")+functionId;return false;}
            if(!visit(r,target,marks,error)) return false;
        }
    }
    marks[index]=2;r.order[r.ordered++]=index;return true;
}
bool prepare(Runtime &r,JsonObjectConst configuration,String &error) {
    JsonVariantConst raw=configuration["functions"];
    if(!raw.isUnbound() && !raw.is<JsonObjectConst>()) {error="functions must be an object";return false;}
    if(raw.size()>MAX_FUNCTIONS) {error="Maximum sixteen functions";return false;}
    r.config["functions"].set(raw.isUnbound()?JsonVariantConst():raw);
    r.config["procedures"].set(configuration["procedures"]);
    r.config["sensor_sources"].set(configuration["sensor_sources"]);
    for(JsonPairConst endpoint:configuration["user_resources"].as<JsonObjectConst>())r.config["endpoint_ids"][std::string(endpoint.key().c_str())]=true;
    JsonArray commandSources=r.config["command_sources"].to<JsonArray>();
    for(JsonPairConst endpoint:configuration["user_resources"].as<JsonObjectConst>())if(endpoint.value()["response_function"].is<const char*>()){
        JsonObject source=commandSources.add<JsonObject>();source["resource_id"]=std::string("function:")+endpoint.value()["response_function"].as<const char*>();
    }
    for(JsonPairConst control:configuration["app_configuration"]["controls"].as<JsonObjectConst>())for(JsonPairConst policy:control.value()["channelPolicies"].as<JsonObjectConst>())if(std::string(policy.value()|"")=="resource_value")commandSources.add(control.value()["inlineConfigurations"][policy.key()]["source"]);
    r.engine.reset(new(std::nothrow) LuaFunctionEngine({&r,read,[]()->uint64_t{return esp_timer_get_time();},resize,[](void *context)->const char *{return static_cast<Runtime *>(context)->lookupError;}}));
    if(!r.engine || !r.engine->ready()) {error="Lua runtime allocation failed";return false;}
    for(JsonPairConst pair:raw.as<JsonObjectConst>()) {
        const char *id=pair.key().c_str(); JsonObjectConst d=pair.value();
        if(!identifier(id) || d.isNull()) {error="Invalid function ID or declaration";return false;}
        for(JsonPairConst field:d) if(strcmp(field.key().c_str(),"source") && strcmp(field.key().c_str(),"returns") &&
            strcmp(field.key().c_str(),"dependencies") && strcmp(field.key().c_str(),"sensor_dependencies") && strcmp(field.key().c_str(),"resource_dependencies") && strcmp(field.key().c_str(),"actuator_dependencies")) {error="Unknown function setting";return false;}
        if(!d["source"].is<const char *>() || !strlen(d["source"].as<const char *>()) ||
            d["source"].as<JsonString>().size()!=strlen(d["source"].as<const char *>()) ||
            !d["returns"].is<JsonObjectConst>() || !d["returns"].size() || d["returns"].size()>MAX_FUNCTION_FIELDS) {error="Function needs source and 1–16 named returns";return false;}
        Definition &def=r.definitions[r.count];def.id=id;
        for(JsonPairConst field:d["returns"].as<JsonObjectConst>()) {
            ScriptField &f=def.fields[def.count++];
            if(!identifier(field.key().c_str()) || !field.value().is<const char *>() || !typeOf(field.value().as<const char *>(),f.type)) {error="Invalid function return declaration";return false;}
            strlcpy(f.name,field.key().c_str(),sizeof(f.name));
        }
        char message[129]{};
        if(!r.engine->compile(r.count,d["source"].as<const char *>(),message,sizeof(message))) {error=String(id)+": "+message;return false;}
        ++r.count;
    }
    JsonDocument manifest{psramJsonAllocator()};
    if(!prepareUserComponentSpecification(configuration,manifest,error))return false;
    for(JsonObjectConst component:manifest["components"].as<JsonArrayConst>()) {
        if(String(component["component_type"] | "")!="sensor")continue;
        const std::string id=component["id"] | "";
        cacheSensorMetadata(r.config,id,component["unit"] | "n/a");
        if(String(component["driver"]|"")=="ResourceSensorDriver")r.config["local_resource_ids"].remove(id);
        if(r.config["sensor_sources"][id].isUnbound() && String(component["driver"] | "")!="ResourceSensorDriver") {
            r.config["sensor_sources"][id]["resource_id"]=std::string("local:")+id;
            r.config["sensor_sources"][id]["return_field"]="value";
        }
    }
    for(JsonObjectConst component:manifest["components"].as<JsonArrayConst>())if(String(component["component_type"]|"").indexOf("actuator")>=0)cacheActuatorMetadata(r.config,component["id"]|"");
    if(!configuration["sensor_sources"].isUnbound() && !configuration["sensor_sources"].is<JsonObjectConst>()) {error="sensor_sources must be an object";return false;}
    for(JsonPairConst pair:r.config["sensor_sources"].as<JsonObjectConst>()) {
        const bool sensorDeclared=!r.config["sensor_units"][pair.key().c_str()].isUnbound();
        JsonObjectConst binding=pair.value();const char *id=binding["resource_id"] | "", *field=binding["return_field"] | "";
        if(!sensorDeclared || binding.size()!=2 || ((!*id)!=(!*field)) || !binding["resource_id"].is<const char *>() || !binding["return_field"].is<const char *>()) {error="Invalid sensor resource binding";return false;}
        String type;
        if(!*id && !*field)continue;
        if(!strncmp(id,"function:",9)) type=r.config["functions"][id+9]["returns"][field] | "";
        else if(!strncmp(id,"local:",6)) {
            bool found=false;
            for(JsonObjectConst item:manifest["components"].as<JsonArrayConst>())if(String(item["id"] | "")==id+6 && String(item["component_type"] | "")=="sensor" && String(item["driver"] | "")!="ResourceSensorDriver")found=true;
            if(found && !strcmp(field,"value"))type="float";
        } else if(configuration["user_resources"][id]["returns"].size()>0)type=configuration["user_resources"][id]["returns"][field] | "";
        if(type!="float" && type!="int" && type!="bool") {error=String("Unavailable numeric source: ")+id+"."+field;return false;}
    }
    for(JsonPairConst f:r.config["functions"].as<JsonObjectConst>()) {
        JsonVariantConst actuatorDependencies=f.value()["actuator_dependencies"];
        if(!actuatorDependencies.isUnbound() && (!actuatorDependencies.is<JsonArrayConst>() || actuatorDependencies.size()>24)){error="Invalid actuator dependencies";return false;}
        for(JsonVariantConst dep:actuatorDependencies.as<JsonArrayConst>())if(!dep.is<const char *>() || r.config["actuator_ids"][dep.as<const char *>()].isUnbound()){error="Unknown actuator dependency";return false;}
        JsonVariantConst dependencies=f.value()["resource_dependencies"];
        if(!dependencies.isUnbound() && (!dependencies.is<JsonArrayConst>() || dependencies.size()>8)){error="Invalid endpoint dependencies";return false;}
        for(JsonVariantConst dep:dependencies.as<JsonArrayConst>())if(!dep.is<const char *>() || !configuration["user_resources"][dep.as<const char *>()].is<JsonObjectConst>()) {
            error=String("Unknown endpoint dependency: ")+(dep|"");return false;
        }
    }
    std::string eventError;
    if(!r.events.prepare(configuration,manifest.as<JsonObjectConst>(),eventError)){error=eventError.c_str();return false;}
    for(JsonPairConst event:configuration["events"].as<JsonObjectConst>())if((event.value()["kind"]=="threshold"||event.value()["kind"]=="function")&&event.value()["source"]["kind"]=="function") {
        JsonObject source=r.config["command_sources"].as<JsonArray>().add<JsonObject>();
        source["resource_id"]=std::string("function:")+(event.value()["source"]["id"]|"");source["return_field"]=event.value()["source"]["field"];
    }
    uint8_t marks[MAX_FUNCTIONS]{};
    for(size_t i=0;i<r.count;++i) if(!visit(r,i,marks,error)) return false;
    if(r.config.overflowed()) {error="Function configuration allocation failed";return false;}
    return true;
}
void sensorView(Runtime &r,const SensorSnapshotEntry &entry) {
    JsonObject view=r.image["sensors"][entry.componentId].to<JsonObject>();
    char *end=nullptr; double number=strtod(entry.reading.value.numericValue.c_str(),&end);
    bool valid=entry.reading.valid && entry.readSucceeded && end && *end==0 && entry.reading.value.numericValue.length() && isfinite(number);
    view["valid"]=valid;view["timestamp"]=entry.reading.timestamp;view["unit"]=entry.reading.unit;
    view["sample_id"]=entry.sampleId;
    if(entry.freshnessKnown)view["age_ms"]=r.capturedAtMs>=entry.sampleAtMs?r.capturedAtMs-entry.sampleAtMs:0;
    if(valid) view["value"]=number;
}
void markRequired(Runtime &r,unsigned index) {
    if(r.definitions[index].required) return;
    r.definitions[index].required=true;
    JsonObjectConst d=r.config["functions"][r.definitions[index].id];
    for(JsonVariantConst dep:d["dependencies"].as<JsonArrayConst>()) {int i=r.find(dep.as<const char *>());if(i>=0)markRequired(r,i);}
    for(JsonVariantConst dep:d["sensor_dependencies"].as<JsonArrayConst>()) {
        int i=r.find(sourceFunction(r.config["sensor_sources"][dep.as<const char *>()]));if(i>=0)markRequired(r,i);
    }
}
}
bool readFunctionNumber(const char *id,const char *field,double &number) {
    if(!runtime||!id||!field)return false;
    const int index=runtime->find(id);
    if(index<0||!runtime->definitions[index].valid)return false;
    JsonVariantConst value=runtime->image["functions"][id][field];
    if(!value.is<double>()||value.is<bool>()||!isfinite(value.as<double>()))return false;
    number=value.as<double>();return true;
}
bool borrowControlImage(ControlImageView &view) {
    view=ControlImageView{};
    if(!runtime || !runtime->hasCycle)return false;
    view.snapshot=&runtime->controlSnapshot;
    view.endpoints=runtime->image["resources"].as<JsonObjectConst>();
    view.events=runtime->image["events"].as<JsonObjectConst>();
    return true;
}
bool copyControlImage(SensorSnapshot &snapshot,JsonDocument &endpoints) {
    if(!runtime||!runtime->hasCycle)return false;
    snapshot=runtime->controlSnapshot;return endpoints.set(runtime->image["resources"]);
}
bool copyFunctionResult(const char *id,JsonDocument &result){
    result.clear();if(!runtime||!runtime->hasCycle||!id)return false;
    const int index=runtime->find(id);if(index<0||!runtime->definitions[index].valid||!runtime->definitions[index].evaluated)return false;
    return result.set(runtime->image["functions"][id])&&!result.overflowed();
}
bool copyScriptImage(JsonDocument &image) {return runtime&&runtime->hasCycle&&image.set(runtime->image);}
bool copyEventImage(JsonDocument &image) {return runtime&&runtime->hasCycle&&image.set(runtime->image["events"]);}
uint64_t controlImageId(){return runtime&&runtime->hasCycle?runtime->imageId:0;}
void readSampleMetadata(SensorSnapshotEntry &entry,JsonVariantConst sample) {
    entry.sampleId=sample["sample_id"]|"";entry.sampleAtMs=sample["sample_at_ms"]|uint64_t(0);
    entry.freshnessKnown=sample["freshness_known"]|false;entry.freshnessLimitMs=sample["freshness_limit_ms"]|0U;
}
void writeSampleMetadata(JsonObject sample,const SensorSnapshotEntry &entry) {
    sample["sample_id"]=entry.sampleId;sample["sample_at_ms"]=entry.sampleAtMs;
    sample["freshness_known"]=entry.freshnessKnown;sample["freshness_limit_ms"]=entry.freshnessLimitMs;
}
bool validateFunctionConfiguration(JsonObjectConst configuration,String &error) {
    std::unique_ptr<Runtime> candidate(new(std::nothrow) Runtime);
    if(!candidate) {error="Function configuration allocation failed";return false;}
    return prepare(*candidate,configuration,error);
}
bool applyFunctionConfiguration(JsonObjectConst configuration,String &error) {
    if(!prepareFunctionConfiguration(configuration,error))return false;
    commitPreparedFunctions();return true;
}
bool prepareFunctionConfiguration(JsonObjectConst configuration,String &error) {
    preparedRuntime.reset(new(std::nothrow) Runtime);
    if(!preparedRuntime){error="Function configuration allocation failed";return false;}
    if(!prepare(*preparedRuntime,configuration,error)){preparedRuntime.reset();return false;}
    if(runtime&&!preparedRuntime->events.retainUnchanged(runtime->events,runtime->image.as<JsonObjectConst>())){error="Event state allocation failed";preparedRuntime.reset();return false;}
    return true;
}
void commitPreparedFunctions(){if(preparedRuntime)runtime.swap(preparedRuntime);preparedRuntime.reset();}
void discardPreparedFunctions(){preparedRuntime.reset();}
bool beginFunctions(String &error) {
    String text,code;uint32_t timestamp=0;
    JsonDocument config{psramJsonAllocator()};
    if(!loadConfigurationJson(text,timestamp,code,error)) {
        if(code!="CONFIGURATION_NOT_FOUND") return false;
        error="";text="{}";
    }
    const DeserializationError parsed=parseConfigurationJson(config,text);
    if(parsed) {error=String("Unable to parse function configuration: ")+parsed.c_str();return false;}
    return applyFunctionConfiguration(config.as<JsonObjectConst>(),error);
}
static void updateRuntime(Runtime &r,SensorSnapshot &snapshot,bool debugging) {
    // Acquisition owns the single controller-cycle deadline. Evaluate every
    // submitted cycle so native, endpoint and derived readings advance together.
    r.capturedAtMs=snapshot.monotonicMilliseconds;
    for(size_t i=0;i<snapshot.sensorCount;++i) {
        const auto &entry=snapshot.sensors[i];char *end=nullptr;
        double n=strtod(entry.rawReading.value.numericValue.c_str(),&end);
        const char *localId=r.config["local_resource_ids"][entry.componentId] | "";
        if(!*localId)continue;
        bool valid=sampleUsable(entry.readSucceeded&&entry.rawReading.valid,entry.freshnessKnown,snapshot.monotonicMilliseconds,entry.sampleAtMs,entry.freshnessLimitMs) && entry.rawReading.value.numericValue.length() && end && !*end && isfinite(n);
        updateLocalResourceSample(r.localValues,localId,valid,entry.rawReading.timestamp,n);
        writeSampleMetadata(r.localValues[localId].as<JsonObject>(),entry);
    }
    r.endpointValues.clear();r.endpointTimes.clear();r.endpointStatus.clear();r.endpointSamples.clear();
    JsonDocument sourceValues{psramJsonAllocator()};
    for(JsonPairConst endpoint:r.config["endpoint_ids"].as<JsonObjectConst>()) {
        const char *id=endpoint.key().c_str();uint32_t timestamp=0;sourceValues.clear();
        JsonObject status=r.endpointStatus[id].to<JsonObject>();
        JsonObject sample=r.endpointSamples[id].to<JsonObject>();
        if(resourceManager.copyValues(id,sourceValues,&timestamp,status,sample)) {
            r.endpointValues[id].set(sourceValues);r.endpointTimes[id]=timestamp;
            // Endpoint sequence is stable while its cached sample is retained.
            sample["sample_id"]=String(id)+":"+String(sample["sequence"].as<uint32_t>());
            sample["sample_at_ms"].set(sample["captured_at_ms"]);sample["freshness_known"]=true;
        }
    }
    for(size_t i=0;i<snapshot.sensorCount;++i) {
        auto &entry=snapshot.sensors[i];JsonObjectConst binding=r.config["sensor_sources"][entry.componentId];
        const char *id=binding["resource_id"] | "", *field=binding["return_field"] | "";
        SensorValue raw;raw.unit=r.config["sensor_units"][entry.componentId] | "n/a";
        double numeric=0;uint32_t timestamp=0;bool valid=false;
        entry.sampleId="";entry.freshnessKnown=false;
        if(*sourceFunction(binding)) {
            // Filled below in dependency order within this same cycle.
        } else if(!strncmp(id,"local:",6)) {
            valid=r.localValues[id]["valid"] | false;
            if(valid){numeric=r.localValues[id][field].as<double>();timestamp=r.localValues[id]["timestamp"] | 0;}
            if(valid)readSampleMetadata(entry,r.localValues[id]);
        } else if(*id) {
            JsonVariantConst value=r.endpointValues[id][field];
            valid=(value.is<double>() || value.is<bool>());
            if(valid){numeric=value.is<bool>()?(value.as<bool>()?1:0):value.as<double>();valid=isfinite(numeric);timestamp=r.endpointTimes[id] | 0;}
            if(valid)readSampleMetadata(entry,r.endpointSamples[id]);
        }
        valid=sampleUsable(valid,entry.freshnessKnown,snapshot.monotonicMilliseconds,entry.sampleAtMs,entry.freshnessLimitMs);
        if(valid){raw.value.numericValue=snapshotNumber(numeric);raw.value.valueType=ValueType::Float64;raw.valid=true;raw.status=MeasurementStatus::Ok;raw.timestamp=timestamp;}
        entry.rawReading=raw;entry.reading=raw;entry.readSucceeded=true;
        if(raw.valid)calibration.correct(entry.componentId,raw,entry.reading);
    }
    r.hasCycle=true;r.imageId=++controlImageSequence;r.sampleId=nextAcquisitionSampleId();
    snapshot.imageId=r.imageId;
    r.image.clear();r.image["sensors"].to<JsonObject>();r.image["functions"].to<JsonObject>();
    for(size_t i=0;i<r.count;++i) {r.definitions[i].required=false;r.definitions[i].evaluated=false;r.definitions[i].valid=false;r.definitions[i].error="";}
    for(size_t i=0;i<snapshot.sensorCount;++i) {
        auto &entry=snapshot.sensors[i];
        if(*sourceFunction(r.config["sensor_sources"][entry.componentId])) {
            entry.reading=SensorValue{};entry.rawReading=SensorValue{};entry.readSucceeded=false;
            int index=r.find(sourceFunction(r.config["sensor_sources"][entry.componentId]));
            if(index>=0) markRequired(r,index);
        }
        sensorView(r,entry);
    }
    for(JsonObjectConst source:r.config["command_sources"].as<JsonArrayConst>()){int index=r.find(sourceFunction(source));if(index>=0)markRequired(r,index);}
    for(JsonPairConst procedure:r.config["procedures"].as<JsonObjectConst>())for(JsonVariantConst dep:procedure.value()["dependencies"].as<JsonArrayConst>()){int i=r.find(dep|"");if(i>=0)markRequired(r,i);}
    for(JsonPairConst procedure:activeProductDefinition().document["procedures"].as<JsonObjectConst>())for(JsonVariantConst dep:procedure.value()["dependencies"].as<JsonArrayConst>()){int i=r.find(dep|"");if(i>=0)markRequired(r,i);}
    auto &clock=snapshot.datetime;
    r.image["clock"]["valid"]=clock.valid;
    if(clock.valid) {
        r.image["clock"]["unix"]=clock.unixTimestamp;
        r.image["clock"]["year"]=clock.year;r.image["clock"]["month"]=clock.month;r.image["clock"]["day"]=clock.day;
        r.image["clock"]["hour"]=clock.hour;r.image["clock"]["minute"]=clock.minute;r.image["clock"]["second"]=clock.second;r.image["clock"]["weekday"]=clock.weekday;
    }
    auto &registry=productComponentRegistry();
    for(size_t i=0;i<registry.instanceCount();++i) {
        const char *id=registry.componentIdAt(i);auto *component=registry.find(id);
        auto *actuator=component?component->asActuatorDriver():nullptr;if(!actuator)continue;
        NumericValue value;bool valid=actuator->get(value);char *end=nullptr;double n=strtod(value.numericValue.c_str(),&end);
        valid=valid && value.numericValue.length() && end && !*end && isfinite(n);
        r.image["actuators"][id]["valid"]=valid;
        if(valid) {
            r.image["actuators"][id]["value"]=n;
            r.image["actuators"][id]["state"]=n!=0;
        }
    }
    r.image["resources"].set(r.endpointValues);
    r.image["status"]["endpoints"].set(r.endpointStatus);
    for(JsonPairConst local:r.localValues.as<JsonObjectConst>()) if(local.value()["valid"].as<bool>()) r.image["resources"][local.key().c_str()].set(local.value());
    r.engine->beginImage();
    for(size_t position=0;position<r.ordered;++position) {
        unsigned index=r.order[position];auto &d=r.definitions[index];if(!d.required)continue;
        r.active=index;r.handleCount=1;r.handles[0]=r.image.as<JsonVariantConst>();r.scopes[0]=0;
        ScriptResult result;
        bool dependenciesValid=true;
        JsonObjectConst declaration=r.config["functions"][d.id];
        JsonArrayConst dependencies=declaration["dependencies"];
        for(JsonVariantConst dependency:dependencies) {
            int upstream=r.find(dependency.as<const char *>());
            if(upstream<0 || !r.definitions[upstream].valid) dependenciesValid=false;
        }
        // Sensor dependency declarations establish order; .valid remains readable
        // so a script can explicitly choose a fallback for unavailable readings.
        if(!dependenciesValid) {
            for(JsonVariantConst dependency:dependencies){int upstream=r.find(dependency.as<const char *>());if(upstream<0||!r.definitions[upstream].valid){snprintf(result.error,sizeof(result.error),"Invalid function dependency: %s",dependency.as<const char *>());break;}}
        }
        else if(r.image.overflowed()) strlcpy(result.error,"Snapshot allocation failed",sizeof(result.error));
        else r.engine->evaluate(index,d.fields,d.count,result);
        d.evaluated=true;d.valid=result.valid;d.error=result.error;d.duration=result.durationUs;
        if(result.valid) for(size_t field=0;field<d.count;++field) {
            auto target=r.image["functions"][d.id][d.fields[field].name];auto &v=result.values[field];
            if(v.type==ScriptType::Bool) target.set(v.boolean);
            else if(v.type==ScriptType::String) target.set(v.text);
            else target.set(v.number);
        }
        if(r.image.overflowed()) {
            result.valid=false;d.valid=false;d.error="Function output allocation failed";
            r.image["functions"].remove(d.id);
        }
        if(result.valid){d.lastSuccessImage=r.imageId;d.lastSuccessTimestamp=clock.valid?clock.unixTimestamp:0;r.lastSuccessfulValues[d.id].set(r.image["functions"][d.id]);}
        for(size_t i=0;i<snapshot.sensorCount;++i) {
            auto &entry=snapshot.sensors[i];JsonObjectConst binding=r.config["sensor_sources"][entry.componentId];
            if(String(sourceFunction(binding))!=d.id)continue;
            JsonVariantConst value=r.image["functions"][d.id][binding["return_field"] | ""];
            SensorValue raw;
            if(result.valid && (value.is<double>() || value.is<bool>())) {
                double numeric=value.is<bool>()?(value.as<bool>()?1:0):value.as<double>();
                raw.value.numericValue=snapshotNumber(numeric);raw.value.valueType=ValueType::Float64;
                raw.unit=r.config["sensor_units"][entry.componentId] | "n/a";raw.timestamp=clock.valid?clock.unixTimestamp:0;raw.valid=true;raw.status=MeasurementStatus::Ok;
                entry.sampleId=r.sampleId;entry.sampleAtMs=r.capturedAtMs;entry.freshnessKnown=true;
                entry.freshnessLimitMs=std::max<uint32_t>(15000,controllerCycleSeconds()*2000+4000);
            }
            entry.rawReading=raw;entry.reading=raw;entry.readSucceeded=true;
            if(raw.valid) calibration.correct(entry.componentId,raw,entry.reading);
            sensorView(r,entry);
        }
    }
    // Events are evaluated only after every derived reading is complete.
    r.events.copyState(r.eventCycleState);
    r.events.evaluate(r.image);
    if(r.image.overflowed())r.image.remove("events");
    r.controlSnapshot=snapshot;
    if(!debugging)resourceManager.acquisitionCycle(); // Results become eligible in a later snapshot.
}
void updateFunctions(SensorSnapshot &snapshot){if(runtime)updateRuntime(*runtime,snapshot,false);}
bool beginDebugFunctions(JsonObjectConst configuration,String &error){
    debugRuntime.reset(new(std::nothrow) Runtime);
    if(!debugRuntime||!prepare(*debugRuntime,configuration,error)){debugRuntime.reset();return false;}
    if(runtime&&!debugRuntime->events.retainUnchanged(runtime->events,runtime->image.as<JsonObjectConst>())){error="Debug event state allocation failed";debugRuntime.reset();return false;}
    if(runtime&&!debugRuntime->eventCycleState.set(runtime->eventCycleState)){error="Debug event checkpoint allocation failed";debugRuntime.reset();return false;}
    return true;
}
void endDebugFunctions(){debugRuntime.reset();}
bool acquireDebugFunctions(SensorSnapshot &snapshot,JsonDocument &image){
    if(!debugRuntime)return false;
    if(debugRuntime->hasDebugEventEvaluation){
        if(!debugRuntime->events.restoreState(debugRuntime->debugNextEventState.as<JsonVariantConst>()))return false;
        debugRuntime->hasDebugEventEvaluation=false;
    }
    updateRuntime(*debugRuntime,snapshot,true);
    return !debugRuntime->image.overflowed()&&image.set(debugRuntime->image);
}
bool evaluateDebugFunctions(JsonDocument &image,JsonArrayConst roots,JsonObject traces,bool recalculate,JsonArrayConst overrides){
    if(!debugRuntime)return false;
    auto &r=*debugRuntime;if(!r.image.set(image))return false;
    const auto pinned=[&](const char *id){for(JsonObjectConst edit:overrides)if(edit["collection"]=="sensors"&&edit["id"]==id)return true;return false;};
    const auto publishSensor=[&](const char *id,JsonObjectConst binding,bool sourceValid){
        if(pinned(id))return;
        const char *resource=binding["resource_id"]|"",*field=binding["return_field"]|"";
        JsonVariantConst value=*sourceFunction(binding)?r.image["functions"][resource+9][field]:r.image["resources"][resource][field];
        SensorValue raw,corrected;raw.unit=r.config["sensor_units"][id]|"n/a";
        raw.valid=sourceValid&&(value.is<double>()||value.is<bool>());raw.status=raw.valid?MeasurementStatus::Ok:MeasurementStatus::Error;
        if(raw.valid){raw.value.numericValue=snapshotNumber(value.is<bool>()?(value.as<bool>()?1:0):value.as<double>());raw.value.valueType=ValueType::Float64;raw.timestamp=r.image["clock"]["unix"]|0U;}
        corrected=raw;if(raw.valid)calibration.correct(id,raw,corrected);
        JsonObject sensor=r.image["sensors"][id].as<JsonObject>();sensor["valid"]=corrected.valid;sensor.remove("value");
        sensor.remove("raw_value");if(corrected.valid){sensor["value"]=corrected.value.numericValue.toDouble();sensor["raw_value"]=raw.value.numericValue.toDouble();}
        const String key=String("sensor:")+id;JsonObject trace=traces[key].to<JsonObject>();
        trace["valid"]=corrected.valid;trace["inputs"][resource][field].set(value);trace["outputs"].set(sensor);
        trace["reason"]=corrected.valid?"Derived reading recalculated from current debug inputs":"Source unavailable; derived reading invalid";
    };
    if(recalculate){
        JsonObjectConst bindings=r.config["sensor_sources"];
        for(JsonPairConst sensor:bindings){const char *id=sensor.key().c_str();if(pinned(id))continue;
            if(*sourceFunction(sensor.value())){r.image["sensors"][id]["valid"]=false;r.image["sensors"][id].remove("value");}
            else if(strncmp(sensor.value()["resource_id"]|"","local:",6))publishSensor(id,sensor.value(),true);
        }
    }
    for(size_t i=0;i<r.count;++i){r.definitions[i].required=false;r.definitions[i].valid=false;}
    // Sensors and endpoint caches terminate the debug dependency graph. Their
    // source functions were already evaluated during acquisition.
    auto mark=[&](auto &&self,unsigned i)->void{
        if(r.definitions[i].required)return;
        r.definitions[i].required=true;
        JsonArrayConst dependencies=r.config["functions"][r.definitions[i].id]["dependencies"];
        for(JsonVariantConst dep:dependencies){
            int index=r.find(dep|"");if(index>=0)self(self,unsigned(index));}
    };
    for(JsonVariantConst root:roots){int i=r.find(root|"");if(i>=0)mark(mark,unsigned(i));else return false;}
    r.engine->beginImage();
    for(size_t p=0;p<r.ordered;++p){unsigned index=r.order[p];auto &d=r.definitions[index];if(!d.required)continue;
        r.active=index;r.handleCount=1;r.handles[0]=r.image.as<JsonVariantConst>();r.scopes[0]=0;
        const String key=String("function:")+d.id;JsonObject trace=traces[key].to<JsonObject>();
        r.debugReads=trace["inputs"].to<JsonObject>();r.image["functions"].remove(d.id);
        ScriptResult result;bool deps=true;
        JsonArrayConst dependencies=r.config["functions"][d.id]["dependencies"];
        for(JsonVariantConst dep:dependencies){int i=r.find(dep|"");if(i<0||!r.definitions[i].valid)deps=false;}
        if(deps)r.engine->evaluate(index,d.fields,d.count,result);else strlcpy(result.error,"Function dependency failed",sizeof(result.error));
        d.valid=result.valid;trace["valid"]=result.valid;trace["error"]=result.error;trace["duration_us"]=result.durationUs;
        if(result.valid)for(size_t f=0;f<d.count;++f){auto out=r.image["functions"][d.id][d.fields[f].name];auto &v=result.values[f];if(v.type==ScriptType::Bool)out.set(v.boolean);else if(v.type==ScriptType::String)out.set(v.text);else out.set(v.number);}
        trace["outputs"].set(r.image["functions"][d.id]);r.debugReads=JsonObject();
        if(recalculate){JsonObjectConst bindings=r.config["sensor_sources"];for(JsonPairConst sensor:bindings)if(d.id==sourceFunction(sensor.value()))publishSensor(sensor.key().c_str(),sensor.value(),result.valid);}
    }
    return !r.image.overflowed()&&image.set(r.image);
}
bool evaluateDebugEvents(JsonDocument &image){
    if(!debugRuntime)return false;
    auto &r=*debugRuntime;
    JsonDocument saved{psramJsonAllocator()};if(!r.events.copyState(saved))return false;
    if(!r.events.restoreState(r.eventCycleState.as<JsonVariantConst>()))return false;
    r.events.evaluate(image);const bool ok=!image.overflowed()&&r.events.copyState(r.debugNextEventState);
    r.hasDebugEventEvaluation=ok;
    return r.events.restoreState(saved.as<JsonVariantConst>())&&ok;
}
void invalidateDebugEvaluation(){if(debugRuntime)debugRuntime->hasDebugEventEvaluation=false;}
void appendDebugEventState(const char *id,JsonObject trace){
    if(!debugRuntime)return;
    trace["inputs"]["previous_state"].set(debugRuntime->eventCycleState[id]);
    trace["outputs"]["next_state"].set(debugRuntime->debugNextEventState[id]);
}
void appendFunctionCapabilities(JsonObject data) {
    data["engine"]="lua";data["version"]="5.5.1";data["max_instances"]=MAX_FUNCTIONS;
    size_t builtinCount=0;const auto *catalogue=scriptBuiltins(builtinCount);
    JsonArray methods=data["builtins"].to<JsonArray>();
    for(size_t i=0;i<builtinCount;++i){JsonObject item=methods.add<JsonObject>();item["collection"]=catalogue[i].collection;item["name"]=catalogue[i].name;item["signature"]=catalogue[i].signature;item["description"]=catalogue[i].description;}
    data["max_source_bytes"]=4096;data["max_return_fields"]=MAX_FUNCTION_FIELDS;
    JsonArray sensors=data["sensor_ids"].to<JsonArray>();
    JsonArray actuators=data["actuator_ids"].to<JsonArray>();
    JsonArray locals=data["local_resources"].to<JsonArray>();
    const auto manifest=activeProductDefinition().document.as<JsonObjectConst>();
    for(JsonObjectConst c:manifest["components"].as<JsonArrayConst>())if(String(c["component_type"] | "")=="sensor" && String(c["driver"] | "")!="ResourceSensorDriver") {
        JsonObject local=locals.add<JsonObject>();local["id"]=String("local:")+String(c["id"] | "");local["kind"]=String(c["driver"] | "")=="DummySensorDriver"?"simulator":"local";local["returns"]["value"]="float";
    }
    auto &registry=productComponentRegistry();
    for(size_t i=0;i<registry.instanceCount();++i) {
        const char *id=registry.componentIdAt(i);auto *component=registry.find(id);
        if(component && component->asSensorDriver())sensors.add(id);
        if(component && component->asActuatorDriver())actuators.add(id);
    }
}
void appendFunctionStatus(JsonObject data) {
    data["reboot_required"]=pendingConfigurationReboot();
    data["engine"]="lua";data["version"]="5.5.1";data["max_instances"]=MAX_FUNCTIONS;
    data["image_id"]=runtime?runtime->imageId:0;
    data["snapshot_timestamp"]=runtime?(runtime->image["clock"]["unix"]|0U):0U;
    data["heap_bytes"]=runtime?runtime->engine->heapBytes():0;data["peak_heap_bytes"]=runtime?runtime->engine->peakBytes():0;
    JsonArray functions=data["functions"].to<JsonArray>();
    if(!runtime)return;
    for(size_t i=0;i<runtime->count;++i) {
        auto &d=runtime->definitions[i];JsonObject item=functions.add<JsonObject>();
        item["id"]=d.id;item["state"]=!d.required?"DORMANT":(!d.evaluated?"PENDING":(d.valid?"OK":"ERROR"));
        item["valid"]=d.valid;item["error"]=d.error;item["duration_us"]=d.duration;
        item["last_successful_image_id"]=d.lastSuccessImage;item["last_successful_timestamp"]=d.lastSuccessTimestamp;
        if(!d.valid&&d.lastSuccessImage)item["last_valid_values"].set(runtime->lastSuccessfulValues[d.id]);
        if(d.valid)item["values"].set(runtime->image["functions"][d.id]);
    }
}
}
