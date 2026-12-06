#include "scripting/prakiva_functions.h"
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
};
struct Runtime {
    static void *operator new(size_t size,const std::nothrow_t &) noexcept {
        return heap_caps_malloc(size,psramFound()?MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT:MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
    }
    static void operator delete(void *ptr) noexcept {heap_caps_free(ptr);}
    JsonDocument config{psramJsonAllocator()}, image{psramJsonAllocator()};
    JsonDocument localValues{psramJsonAllocator()}, lastDerived{psramJsonAllocator()};
    JsonDocument endpointValues{psramJsonAllocator()}, endpointTimes{psramJsonAllocator()};
    JsonVariantConst handles[256];
    uint8_t scopes[256]{};
    unsigned parents[256]{};
    char keys[256][97]{};
    unsigned handleCount=0, active=0;
    Definition definitions[MAX_FUNCTIONS];
    unsigned order[MAX_FUNCTIONS];
    size_t count=0, ordered=0;
    uint64_t imageId=0;
    uint32_t lastCycle=0;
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
void *resize(void *ptr,size_t bytes) {
    if(!bytes) { heap_caps_free(ptr); return nullptr; }
    return heap_caps_realloc(ptr,bytes,psramFound()?MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT:MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
}
bool read(void *context,unsigned handle,const char *key,ScriptValue &out) {
    auto &r=*static_cast<Runtime *>(context);
    if(handle>=r.handleCount) return false;
    JsonVariantConst parent=r.handles[handle];
    if(r.scopes[handle]==3 && strncmp(key,"local:",6) && !r.listed("resource_dependencies",key))return false;
    if(r.scopes[handle]==1 && (r.config["sensor_units"][key].isUnbound() || !r.listed("sensor_dependencies",key)))return false;
    if(r.scopes[handle]==4 && (r.config["actuator_ids"][key].isUnbound() || !r.listed("actuator_dependencies",key)))return false;
    if(r.scopes[handle]==2 && !r.listed("dependencies",key)) return false;
    JsonVariantConst value=parent[key];
    if(value.isNull() || value.isUnbound()) return false;
    if(value.is<JsonObjectConst>()) {
        for(unsigned i=1;i<r.handleCount;++i) if(r.parents[i]==handle && !strcmp(r.keys[i],key)) {
            out.type=ScriptType::Object;out.object=i;return true;
        }
        if(r.handleCount==256) return false;
        out.type=ScriptType::Object;out.object=r.handleCount;
        r.parents[r.handleCount]=handle;strlcpy(r.keys[r.handleCount],key,sizeof(r.keys[0]));
        r.scopes[r.handleCount]=handle==0 ? (!strcmp(key,"sensors")?1:(!strcmp(key,"functions")?2:(!strcmp(key,"resources")?3:(!strcmp(key,"actuators")?4:0)))) : 0;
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
    r.config["sensor_sources"].set(configuration["sensor_sources"]);
    r.engine.reset(new(std::nothrow) LuaFunctionEngine({&r,read,[]()->uint64_t{return esp_timer_get_time();},resize}));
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
        } else if(String(configuration["user_resources"][id]["direction"] | "")=="in")type=configuration["user_resources"][id]["returns"][field] | "";
        if(type!="float" && type!="int" && type!="bool") {error=String("Unavailable numeric source: ")+id+"."+field;return false;}
    }
    for(JsonPairConst f:r.config["functions"].as<JsonObjectConst>()) {
        JsonVariantConst actuatorDependencies=f.value()["actuator_dependencies"];
        if(!actuatorDependencies.isUnbound() && (!actuatorDependencies.is<JsonArrayConst>() || actuatorDependencies.size()>24)){error="Invalid actuator dependencies";return false;}
        for(JsonVariantConst dep:actuatorDependencies.as<JsonArrayConst>())if(!dep.is<const char *>() || r.config["actuator_ids"][dep.as<const char *>()].isUnbound()){error="Unknown actuator dependency";return false;}
        JsonVariantConst dependencies=f.value()["resource_dependencies"];
        if(!dependencies.isUnbound() && (!dependencies.is<JsonArrayConst>() || dependencies.size()>8)){error="Invalid endpoint dependencies";return false;}
        for(JsonVariantConst dep:dependencies.as<JsonArrayConst>())if(!dep.is<const char *>() || String(configuration["user_resources"][dep.as<const char *>()]["direction"]|"")!="in") {
            error=String("Unknown IN endpoint dependency: ")+(dep|"");return false;
        }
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
bool validateFunctionConfiguration(JsonObjectConst configuration,String &error) {
    std::unique_ptr<Runtime> candidate(new(std::nothrow) Runtime);
    if(!candidate) {error="Function configuration allocation failed";return false;}
    return prepare(*candidate,configuration,error);
}
bool applyFunctionConfiguration(JsonObjectConst configuration,String &error) {
    std::unique_ptr<Runtime> candidate(new(std::nothrow) Runtime);
    if(!candidate) {error="Function configuration allocation failed";return false;}
    if(!prepare(*candidate,configuration,error)) return false;
    runtime.swap(candidate);return true;
}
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
bool isFunctionSensor(const char *id) {
    return runtime && *sourceFunction(runtime->config["sensor_sources"][id]);
}
void updateFunctions(SensorSnapshot &snapshot) {
    if(!runtime) return;
    Runtime &r=*runtime;
    uint32_t now=millis();
    bool due=!r.hasCycle || uint32_t(now-r.lastCycle)>=controllerCycleSeconds()*1000;
    for(size_t i=0;i<snapshot.sensorCount;++i) {
        const auto &entry=snapshot.sensors[i];char *end=nullptr;
        double n=strtod(entry.rawReading.value.numericValue.c_str(),&end);
        const char *localId=r.config["local_resource_ids"][entry.componentId] | "";
        if(!*localId)continue;
        bool valid=entry.readSucceeded && entry.rawReading.valid && entry.rawReading.value.numericValue.length() && end && !*end && isfinite(n);
        updateLocalResourceSample(r.localValues,localId,valid,entry.rawReading.timestamp,n);
    }
    if(due) {
    r.endpointValues.clear();r.endpointTimes.clear();
    JsonDocument sourceValues{psramJsonAllocator()};
    const auto &catalogue=productResourceRegistry();
    for(size_t i=0;i<catalogue.instanceCount();++i) {
        const char *id=catalogue.at(i)["id"] | "";uint32_t timestamp=0;sourceValues.clear();
        if(resourceManager.copyValues(id,sourceValues,&timestamp)) {
            r.endpointValues[id].set(sourceValues);r.endpointTimes[id]=timestamp;
        }
    }
    }
    for(size_t i=0;i<snapshot.sensorCount;++i) {
        auto &entry=snapshot.sensors[i];JsonObjectConst binding=r.config["sensor_sources"][entry.componentId];
        const char *id=binding["resource_id"] | "", *field=binding["return_field"] | "";
        SensorValue raw;raw.unit=r.config["sensor_units"][entry.componentId] | "n/a";
        double numeric=0;uint32_t timestamp=0;bool valid=false;
        if(*sourceFunction(binding)) {
            if(!due && r.lastDerived[entry.componentId]["valid"].as<bool>()) {
                numeric=r.lastDerived[entry.componentId]["value"];timestamp=r.lastDerived[entry.componentId]["timestamp"];valid=true;
            }
        } else if(!strncmp(id,"local:",6)) {
            valid=r.localValues[id]["valid"] | false;
            if(valid){numeric=r.localValues[id][field].as<double>();timestamp=r.localValues[id]["timestamp"] | 0;}
        } else if(*id) {
            JsonVariantConst value=r.endpointValues[id][field];
            valid=(value.is<double>() || value.is<bool>());
            if(valid){numeric=value.is<bool>()?(value.as<bool>()?1:0):value.as<double>();valid=isfinite(numeric);timestamp=r.endpointTimes[id] | 0;}
        }
        if(valid){raw.value.numericValue=snapshotNumber(numeric);raw.value.valueType=ValueType::Float64;raw.valid=true;raw.status=MeasurementStatus::Ok;raw.timestamp=timestamp;}
        entry.rawReading=raw;entry.reading=raw;entry.readSucceeded=true;
        if(raw.valid)calibration.correct(entry.componentId,raw,entry.reading);
    }
    if(!due)return;
    r.lastDerived.clear();
    r.hasCycle=true;r.lastCycle=now;++r.imageId;
    r.image.clear();r.image["sensors"].to<JsonObject>();r.image["functions"].to<JsonObject>();
    for(size_t i=0;i<r.count;++i) {r.definitions[i].required=false;r.definitions[i].evaluated=false;r.definitions[i].valid=false;r.definitions[i].error="";}
    for(size_t i=0;i<snapshot.sensorCount;++i) {
        auto &entry=snapshot.sensors[i];
        if(isFunctionSensor(entry.componentId.c_str())) {
            entry.reading=SensorValue{};entry.rawReading=SensorValue{};entry.readSucceeded=false;
            int index=r.find(sourceFunction(r.config["sensor_sources"][entry.componentId]));
            if(index>=0) markRequired(r,index);
        }
        sensorView(r,entry);
    }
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
        if(!dependenciesValid) strlcpy(result.error,"Dependency is invalid in this image",sizeof(result.error));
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
        for(size_t i=0;i<snapshot.sensorCount;++i) {
            auto &entry=snapshot.sensors[i];JsonObjectConst binding=r.config["sensor_sources"][entry.componentId];
            if(String(sourceFunction(binding))!=d.id)continue;
            JsonVariantConst value=r.image["functions"][d.id][binding["return_field"] | ""];
            SensorValue raw;
            if(result.valid && (value.is<double>() || value.is<bool>())) {
                double numeric=value.is<bool>()?(value.as<bool>()?1:0):value.as<double>();
                raw.value.numericValue=snapshotNumber(numeric);raw.value.valueType=ValueType::Float64;
                raw.unit=r.config["sensor_units"][entry.componentId] | "n/a";raw.timestamp=clock.valid?clock.unixTimestamp:0;raw.valid=true;raw.status=MeasurementStatus::Ok;
            }
            r.lastDerived[entry.componentId]["valid"]=raw.valid;
            if(raw.valid) {r.lastDerived[entry.componentId]["value"]=strtod(raw.value.numericValue.c_str(),nullptr);r.lastDerived[entry.componentId]["timestamp"]=raw.timestamp;}
            entry.rawReading=raw;entry.reading=raw;entry.readSucceeded=true;
            if(raw.valid) calibration.correct(entry.componentId,raw,entry.reading);
            sensorView(r,entry);
        }
    }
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
    JsonDocument manifest{psramJsonAllocator()};deserializeJson(manifest,activeProductProjections().runtimeManifestJson);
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
        if(d.valid)item["values"].set(runtime->image["functions"][d.id]);
    }
}
}
