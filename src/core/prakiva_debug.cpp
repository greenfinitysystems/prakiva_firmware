#include "core/prakiva_debug.h"
#include "core/prakiva_psram_object.h"
#include "core/prakiva_json.h"
#include "core/prakiva_storage.h"
#include "core/prakiva_ota.h"
#include "scripting/prakiva_functions.h"
#include "scripting/prakiva_procedures.h"
#include "scheduler/prakiva_scheduler.h"
#include "product/prakiva_resource_manager.h"
#include "product/prakiva_endpoint_contract.h"
#include "core/prakiva_time.h"
#include "product/prakiva_product_runtime.h"
#include <esp_timer.h>
#include <cmath>
#include <cstring>
namespace prakiva {
namespace {
constexpr uint32_t LEASE_MS=300000;
struct DebugState {
    JsonDocument configuration{psramJsonAllocator()},baseline{psramJsonAllocator()},working{psramJsonAllocator()},overrides{psramJsonAllocator()},traces{psramJsonAllocator()};
    JsonDocument policyStart{psramJsonAllocator()},policyNext{psramJsonAllocator()};
    JsonDocument fetched{psramJsonAllocator()},lastCall{psramJsonAllocator()};
    JsonDocument controlTraces{psramJsonAllocator()},inspection{psramJsonAllocator()};
    uint32_t inputRevision=0,controlRevision=0;
    bool inputsPrepared=false,hasControl=false;
    String callingEndpoint;
    SensorSnapshot snapshot;
    uint32_t touched=0,revision=0,cycle=0;
    bool acquiring=false,exiting=false;
    String error;
};
PsramObject<DebugState> state;
void finish(){endDebugFunctions();state.reset();resourceManager.resumeAfterDebug();restartAcquisitionCadence();scheduler.resumeAfterDebug();}
void annotateRawInputs(){
    for(size_t i=0;i<state->snapshot.sensorCount;++i){const auto &sensor=state->snapshot.sensors[i];
        if(sensor.readSucceeded&&sensor.rawReading.valid){const double value=sensor.rawReading.value.numericValue.toDouble();if(std::isfinite(value))state->baseline["sensors"][sensor.componentId]["raw_value"]=value;}}
}
void overlay(JsonDocument &image){
    JsonObjectConst fetched=state->fetched.as<JsonObjectConst>();
    for(JsonPairConst endpoint:fetched){image["resources"].remove(endpoint.key());image["resources"][endpoint.key()].set(endpoint.value()["values"]);image["status"]["endpoints"][endpoint.key()].set(endpoint.value()["status"]);}

    for(JsonObjectConst edit:state->overrides.as<JsonArrayConst>()){
        const char *collection=edit["collection"],*id=edit["id"],*field=edit["field"];
        if(!strcmp(collection,"endpoint_status"))image["status"]["endpoints"][id][field].set(edit["value"]);
        else if(!strcmp(collection,"clock"))image["clock"][field].set(edit["value"]);
        else image[collection][id][field].set(edit["value"]);
        if(!strcmp(collection,"events"))image[collection][id]["valid"]=true;
    }
    JsonObject sensors=image["sensors"].as<JsonObject>();
    for(JsonPair sensor:sensors)if(sensor.value()["valid"]!=true)sensor.value().remove("value");
    JsonObject actuators=image["actuators"].as<JsonObject>();
    for(JsonPair actuator:actuators){if(actuator.value()["valid"]!=true){actuator.value().remove("value");actuator.value().remove("state");}else if(actuator.value()["value"].is<double>())actuator.value()["state"]=actuator.value()["value"].as<double>()!=0;}
    JsonObject resources=image["resources"].as<JsonObject>();
    for(JsonPair resource:resources)if(!strncmp(resource.key().c_str(),"local:",6)&&resource.value()["valid"]!=true)resource.value().remove("value");
    JsonObject endpoints=image["status"]["endpoints"].as<JsonObject>();
    for(JsonPair endpoint:endpoints)if(endpoint.value()["valid"]!=true)image["resources"].remove(endpoint.key());
}
bool refreshWorking(){state->traces.to<JsonObject>();return state->working.set(state->baseline)&&(overlay(state->working),!state->working.overflowed());}
void status(JsonObject response){
    response["contract_version"]=1;response["active"]=bool(state);response["physical_dispatch"]=false;
    response["state"]=!state?"IDLE":state->exiting?"EXITING":state->acquiring?"ACQUIRING":"FROZEN";
    response["lease_ms"]=LEASE_MS;response["workflow_version"]=1;
    if(!state)return;
    const bool inputsReady=state->inputsPrepared&&state->inputRevision==state->revision;
    response["inputs_ready"]=inputsReady;response["input_revision"]=state->inputRevision;
    response["policies_ready"]=inputsReady&&state->hasControl&&state->controlRevision==state->revision;
    if(state->hasControl)response["control_revision"]=state->controlRevision;else response["control_revision"]=nullptr;
    if(state->controlTraces.is<JsonObject>())response["control_traces"].set(state->controlTraces);else response["control_traces"].to<JsonObject>();
    response["inspection"].set(state->inspection);
    response["calling_endpoint"]=state->callingEndpoint;response["last_call"].set(state->lastCall);
    response["cycle"]=state->cycle;response["revision"]=state->revision;response["error"]=state->error;
    response["remaining_ms"]=LEASE_MS-std::min<uint32_t>(LEASE_MS,millis()-state->touched);
    if(state->working.is<JsonObject>())response["image"].set(state->working);else response["image"].to<JsonObject>();
    if(state->baseline.is<JsonObject>())response["baseline"].set(state->baseline);else response["baseline"].to<JsonObject>();
    response["overrides"].set(state->overrides);
    if(state->traces.is<JsonObject>())response["traces"].set(state->traces);else response["traces"].to<JsonObject>();
}
void root(JsonArray roots,const char *id){if(!id||!*id)return;for(JsonVariantConst v:roots)if(v==id)return;roots.add(id);}
void eventRoot(JsonArray roots,const char *id){JsonObjectConst e=state->configuration["events"][id];if(e["source"]["kind"]=="function")root(roots,e["source"]["id"]|"");}
void policyRoots(JsonArray roots,const char *capability,const char *channel){
    JsonObjectConst control=state->configuration["app_configuration"]["controls"][capability];JsonObjectConst settings=control["inlineConfigurations"][channel];
    const char *id=settings["source"]["resource_id"]|"";if(!strncmp(id,"function:",9))root(roots,id+9);
    if(control["channelPolicies"][channel]=="event_control"){eventRoot(roots,settings["flip_event"]|"");eventRoot(roots,settings["flop_event"]|"");}
}
void traceEvent(const char *id){
    JsonObjectConst e=state->configuration["events"][id];const String key=String("event:")+id;
    JsonObject t=state->traces[key].to<JsonObject>();t["settings"].set(e);t["outputs"].set(state->working["events"][id]);t["valid"]=state->working["events"][id]["valid"]==true;
    if(e["kind"]=="threshold"||e["kind"]=="function"){
        const char *collection=e["source"]["kind"]=="sensor"?"sensors":e["source"]["kind"]=="function"?"functions":"resources";
        const char *source=e["source"]["id"]|"";t["inputs"][collection][source].set(state->working[collection][source]);
    }else if(e["kind"]=="in_received")t["inputs"]["endpoint_status"].set(state->working["status"]["endpoints"][e["endpoint_id"].as<const char*>()]);
    else if(e["kind"]=="schedule")t["inputs"]["clock"].set(state->working["clock"]);
    else t["inputs"]["cycle"].set(state->working["events"][id]["data"]["cycle"]);
    appendDebugEventState(id,t);
    bool forced=false;for(JsonObjectConst edit:state->overrides.as<JsonArrayConst>())if(edit["collection"]=="events"&&edit["id"]==id)forced=true;
    if(forced)t["reason"]="Event flag forced by user; condition/rearm state shown separately";
    else if(t["valid"]!=true)t["reason"]="Source unavailable or invalid";
    else if(e["kind"]=="threshold"){
        if(t["outputs"]["flag"]==true)t["reason"]="Threshold condition met while armed";
        else if(t["inputs"]["previous_state"]["armed"]==false)t["reason"]=t["outputs"]["next_state"]["armed"]==true?"Rearmed; waiting for the next crossing":"Waiting for rearm condition";
        else t["reason"]="Threshold condition not met, or initial crossing suppressed";
    }else if(e["kind"]=="function")t["reason"]=t["outputs"]["flag"]==true?"Boolean function returned true":"Boolean function returned false";
    else if(e["kind"]=="in_received")t["reason"]=t["outputs"]["flag"]==true?"New accepted IN call observed":"No new accepted IN call";
    else if(e["kind"]=="cycles")t["reason"]=t["outputs"]["flag"]==true?"Cycle interval matched":"Cycle interval not due";
    else t["reason"]=t["outputs"]["flag"]==true?"Schedule matched":"No new matching schedule minute";
}
void tracePolicy(const char *capability,const char *channel,JsonObject shadows){
    auto &d=*state;
    for(size_t i=0;i<d.snapshot.sensorCount;++i){auto &entry=d.snapshot.sensors[i];JsonObjectConst sensor=d.working["sensors"][entry.componentId];
        entry.readSucceeded=entry.reading.valid=sensor["valid"]==true;entry.reading.status=entry.reading.valid?MeasurementStatus::Ok:MeasurementStatus::Error;
        char numeric[64];snprintf(numeric,sizeof(numeric),"%.17g",sensor["value"].as<double>());
        entry.reading.value.valueType=ValueType::Float64;entry.reading.value.numericValue=numeric;}
    const String id=String("actuator:")+capability+":"+channel;
    JsonObject t=d.traces[id].to<JsonObject>();
    scheduler.preview(capability,channel,d.snapshot,d.working.as<JsonObjectConst>(),shadows[id].is<JsonObject>()?shadows[id].as<JsonObject>():shadows[id].to<JsonObject>(),t);
    const char *component=t["component_id"]|"";
    JsonObjectConst product=activeProductDefinition().document.as<JsonObjectConst>();
    for(JsonObjectConst c:product["components"].as<JsonArrayConst>())if(c["id"]==component){
        t["destination"]["driver"].set(c["driver"]);
        if(!c["procedure_id"].isUnbound())t["destination"]["procedure_id"].set(c["procedure_id"]);
        const char *endpoint=d.configuration["remote_actuators"][component]["resource_id"]|"";
        if(*endpoint){t["destination"]["endpoint_id"]=endpoint;const char *field=d.configuration["user_resources"][endpoint]["command_field"]|"";
            if(*field&&!t["outputs"]["destination_value"].isNull()){
                const char *type=d.configuration["user_resources"][endpoint]["arguments"][field]|"";
                const double value=t["outputs"]["destination_value"].as<double>();
                t["destination"]["argument_type"]=type;
                if(!strcmp(type,"bool")&&(value==0||value==1))t["destination"]["command_argument"][field]=value!=0;
                else if(!strcmp(type,"int")&&std::floor(value)==value&&std::abs(value)<=9007199254740991.)t["destination"]["command_argument"][field]=int64_t(value);
                else if(!strcmp(type,"float"))t["destination"]["command_argument"][field]=value;
                else t["destination"]["error"]="Command incompatible with endpoint argument type";
                t["destination"]["scope"]="Command argument only; fixed/mapped request fields are not expanded";
            }}
        else t["destination"]["resources"].set(c["resources"]);
    }
}
bool saveControlTraces(bool separate=false){
    JsonDocument copy{psramJsonAllocator()},inputs{psramJsonAllocator()};JsonObject object=copy.to<JsonObject>();if(separate)inputs.to<JsonObject>();
    JsonObjectConst records=state->traces.as<JsonObjectConst>();
    for(JsonPairConst trace:records)if(!strncmp(trace.key().c_str(),"event:",6)||!strncmp(trace.key().c_str(),"actuator:",9))object[trace.key()].set(trace.value());else if(separate)inputs[trace.key()].set(trace.value());
    if(copy.overflowed()||inputs.overflowed())return false;
    using std::swap;swap(state->controlTraces,copy);if(separate)swap(state->traces,inputs);state->controlRevision=state->revision;state->hasControl=true;return true;
}
bool evaluatePreparedControl(){
    if(!evaluateDebugEvents(state->working))return false;
    overlay(state->working);
    JsonObjectConst declarations=state->configuration["events"];for(JsonPairConst event:declarations)traceEvent(event.key().c_str());
    JsonDocument shadows{psramJsonAllocator()};if(!shadows.set(state->policyStart))return false;
    JsonObjectConst controls=state->configuration["app_configuration"]["controls"];
    for(JsonPairConst control:controls){JsonObjectConst channels=control.value()["channelPolicies"];for(JsonPairConst channel:channels)tracePolicy(control.key().c_str(),channel.key().c_str(),shadows.as<JsonObject>());}
    if(state->working.overflowed()||state->traces.overflowed()||shadows.overflowed()||!state->policyNext.set(shadows))return false;
    return saveControlTraces(true);
}
}
bool debugActive(){return bool(state);}
void updateDebug(){
    if(!state)return;
    if(uint32_t(millis()-state->touched)>=LEASE_MS&&!state->exiting){state->exiting=true;resourceManager.cancelDebugAcquisition();}
    if(state->exiting){if(resourceManager.finishDebugAcquisition())finish();return;}
    if(!state->acquiring||!resourceManager.finishDebugAcquisition())return;
    auto &d=*state;
    if(!d.callingEndpoint.isEmpty()){
        const String id=d.callingEndpoint;JsonDocument values{psramJsonAllocator()};
        JsonObject cache=d.fetched[id].to<JsonObject>();JsonObject quality=cache["status"].to<JsonObject>();
        resourceManager.copyValues(id.c_str(),values,nullptr,quality);cache["values"].set(values);
        d.lastCall["outputs"].set(values);JsonObject outcome=d.lastCall["status"].to<JsonObject>();resourceManager.appendStatus(id.c_str(),outcome);
        d.lastCall["valid"]=outcome["command_status"]=="SUCCEEDED";d.lastCall["reason"]=outcome["command_status"]=="SUCCEEDED"?"OUT request completed":"OUT request failed; inspect its HTTP status and returned values";d.lastCall["real_request"]=true;
        JsonArray edits=d.overrides.as<JsonArray>();for(size_t n=edits.size();n>0;--n)if(edits[n-1]["id"]==id&&(edits[n-1]["collection"]=="resources"||edits[n-1]["collection"]=="endpoint_status"))edits.remove(n-1);
        d.callingEndpoint="";d.acquiring=false;++d.revision;d.inputsPrepared=false;d.inspection.clear();invalidateDebugEvaluation();d.policyNext.set(d.policyStart);
        if(!refreshWorking())d.error="Debug input allocation failed";
        return;
    }
    d.fetched.clear();d.lastCall.clear();
    if(!acquireDebugSensors(d.snapshot)||!acquireDebugFunctions(d.snapshot,d.baseline)){d.error="Unable to acquire a complete debug image";d.baseline.clear();}
    else annotateRawInputs();
    d.overrides.to<JsonArray>();d.policyStart.set(d.policyNext);++d.cycle;++d.revision;d.acquiring=false;d.inputsPrepared=!d.baseline.isNull();d.inputRevision=d.revision;d.inspection.clear();
    if(!refreshWorking())d.error="Debug image allocation failed";
}
const char *debugOperation(const String &operation,JsonObjectConst request,JsonObject response){
    if(operation=="enter_debug"){
        if(!state){
            if(otaInterlockPhase()!=OtaInterlockPhase::Normal)return "OTA_BUSY";
            if(pendingConfigurationReboot())return "REBOOT_REQUIRED";
            if(proceduresBusy())return "PROCEDURE_BUSY";
            if(!dataAcquisitionReady()||!controlImageId())return "SNAPSHOT_UNAVAILABLE";
            auto candidate=makePsramObject<DebugState>();if(!candidate)return "OUT_OF_MEMORY";
            String json,code,message;uint32_t timestamp=0;
            if(!loadConfigurationJson(json,timestamp,code,message)){if(code!="CONFIGURATION_NOT_FOUND")return "CONFIGURATION_UNAVAILABLE";json="{}";}
            if(parseConfigurationJson(candidate->configuration,json))return "INVALID_CONFIGURATION";
            if(!beginDebugFunctions(candidate->configuration.as<JsonObjectConst>(),message))return "DEBUG_PREPARATION_FAILED";
            if(!resourceManager.pauseForDebug()){endDebugFunctions();return "ENDPOINT_BUSY";}
            state=std::move(candidate);state->touched=millis();
            if(!copyScriptImage(state->baseline)||!copySensorSnapshot(state->snapshot)){finish();return "SNAPSHOT_UNAVAILABLE";}
            annotateRawInputs();
            state->overrides.to<JsonArray>();state->policyStart.to<JsonObject>();state->policyNext.to<JsonObject>();refreshWorking();state->cycle=1;state->inputsPrepared=true;state->inputRevision=state->revision;
        }
    }else if(operation=="exit_debug"){
        if(state){state->exiting=true;resourceManager.cancelDebugAcquisition();updateDebug();}
    }else if(operation=="get_debug"){
        // Status does not extend the lease; only the visible debugger heartbeats.
    }else{
        if(!state)return "DEBUG_NOT_ACTIVE";
        if(operation=="debug_heartbeat")state->touched=millis();
        else {
            if(state->acquiring||state->exiting)return "DEBUG_BUSY";
            if(!request["revision"].is<uint32_t>()||request["revision"].as<uint32_t>()!=state->revision)return "DEBUG_REVISION_CONFLICT";
            state->touched=millis();
            if(state->baseline.isNull()&&operation!="debug_acquire")return "SNAPSHOT_UNAVAILABLE";
            if(operation=="debug_acquire"){
                state->error="";state->acquiring=true;resourceManager.beginDebugAcquisition();
            }else if(operation=="debug_fetch"){
                const char *id=request["id"]|"";JsonObjectConst endpoint=state->configuration["user_resources"][id];
                if(endpoint["direction"]!="out")return "INVALID_DEBUG_TARGET";
                if(!request["arguments"].isUnbound()&&!request["arguments"].is<JsonObjectConst>())return "INVALID_ARGUMENTS";
                JsonDocument payload{psramJsonAllocator()},settings{psramJsonAllocator()},checked{psramJsonAllocator()};std::string error;
                if(!endpointArguments(endpoint,request["arguments"].as<JsonObjectConst>(),payload,error))return "INVALID_ARGUMENTS";
                settings.set(endpoint["request"]);if(!settings.is<JsonObject>())settings.to<JsonObject>();
                for(JsonObjectConst mapping:endpoint["request"]["sensor_mappings"].as<JsonArrayConst>()){
                    if(mapping["include"]==false)continue;
                    const char *sensor=mapping["component_id"]|"",*field=mapping["field"]|"";
                    JsonObjectConst reading=state->working["sensors"][sensor];if(reading["valid"]!=true)return "SNAPSHOT_VALUE_UNAVAILABLE";
                    bool overridden=false;for(JsonObjectConst edit:state->overrides.as<JsonArrayConst>())if(edit["collection"]=="sensors"&&edit["id"]==sensor&&edit["field"]=="value")overridden=true;
                    payload[field].set(!overridden&&!reading["raw_value"].isNull()?reading["raw_value"]:reading["value"]);
                }
                if(endpoint["request"]["include_controller_time"]==true){
                    if(state->working["clock"]["valid"]!=true)return "SNAPSHOT_VALUE_UNAVAILABLE";
                    auto clock=state->working["clock"];const int offset=getScheduleOffsetMinutes();char value[48];
                    snprintf(value,sizeof(value),"%04d-%02d-%02dT%02d:%02d:%02d%c%02d:%02d",clock["year"].as<int>(),clock["month"].as<int>(),clock["day"].as<int>(),clock["hour"].as<int>(),clock["minute"].as<int>(),clock["second"].as<int>(),offset<0?'-':'+',abs(offset)/60,abs(offset)%60);payload["controller_time"]=value;
                }
                if(!endpointValues(endpoint["arguments"],payload.as<JsonObjectConst>(),checked)||measureJson(payload)>ENDPOINT_BODY_LIMIT)return "INVALID_ARGUMENTS";
                settings["sensor_mappings"].to<JsonArray>();settings["include_controller_time"]=false;settings["additional_json"].set(payload);
                if(settings.overflowed()||payload.overflowed())return "OUT_OF_MEMORY";
                if(const char *errorCode=resourceManager.submitDebugRequest(id,settings.as<JsonObjectConst>()))return errorCode;
                state->callingEndpoint=id;state->acquiring=true;state->error="";state->lastCall.to<JsonObject>();state->lastCall["id"]=std::string(id);state->lastCall["inputs"].set(payload);
            }else if(operation=="debug_override"){
                const char *collection=request["collection"]|"",*id=request["id"]|"",*field=request["field"]|"";JsonVariantConst value=request["value"];
                bool allowed=false;const bool finite=value.is<double>()&&!value.is<bool>()&&std::isfinite(value.as<double>());
                if(!strcmp(collection,"sensors")&&!state->baseline["sensors"][id].isNull())allowed=(!strcmp(field,"value")&&finite)||(!strcmp(field,"valid")&&value.is<bool>());
                if(!strcmp(collection,"actuators")&&!state->baseline["actuators"][id].isNull())allowed=(!strcmp(field,"value")&&finite)||(!strcmp(field,"valid")&&value.is<bool>());
                if(!strcmp(collection,"events")&&!state->configuration["events"][id].isNull())allowed=!strcmp(field,"flag")&&value.is<bool>();
                if(!strcmp(collection,"endpoint_status")&&!state->configuration["user_resources"][id].isNull())allowed=(!strcmp(field,"valid")||!strcmp(field,"received"))&&value.is<bool>();
                if(!strcmp(collection,"resources")){
                    const bool local=!strncmp(id,"local:",6)&&!state->baseline["resources"][id].isNull();
                    const char *type=local&&!strcmp(field,"value")?"float":local&&!strcmp(field,"valid")?"bool":state->configuration["user_resources"][id]["returns"][field]|"";
                    allowed=(!strcmp(type,"float")&&finite)||(!strcmp(type,"int")&&finite&&value.as<double>()==std::floor(value.as<double>())&&std::abs(value.as<double>())<=2147483647)||(!strcmp(type,"bool")&&value.is<bool>())||(!strcmp(type,"string")&&value.is<const char*>()&&value.as<JsonString>().size()<=128);
                }
                if(!allowed)return "INVALID_DEBUG_OVERRIDE";
                JsonArray edits=state->overrides.as<JsonArray>();size_t index=edits.size();
                for(size_t i=0;i<edits.size();++i)if(edits[i]["collection"]==collection&&edits[i]["id"]==id&&edits[i]["field"]==field){index=i;break;}
                if(index==edits.size()&&index>=128)return "DEBUG_OVERRIDE_LIMIT";
                JsonObject edit=index==edits.size()?edits.add<JsonObject>():edits[index].as<JsonObject>();
                edit["collection"]=std::string(collection);edit["id"]=std::string(id);edit["field"]=std::string(field);edit["value"].set(value);
                if(state->overrides.overflowed())return "OUT_OF_MEMORY";
                invalidateDebugEvaluation();state->policyNext.set(state->policyStart);
                const bool eventOnly=!strcmp(collection,"events"),wasReady=state->inputsPrepared&&state->inputRevision==state->revision;
                ++state->revision;state->inspection.clear();
                if(eventOnly){overlay(state->working);state->inputsPrepared=wasReady;if(wasReady)state->inputRevision=state->revision;}
                else {state->inputsPrepared=false;if(!refreshWorking())return "OUT_OF_MEMORY";}
            }else if(operation=="debug_reset"){
                invalidateDebugEvaluation();state->policyNext.set(state->policyStart);
                state->overrides.to<JsonArray>();++state->revision;state->inspection.clear();state->inputsPrepared=!state->fetched.size();state->inputRevision=state->revision;if(!refreshWorking())return "OUT_OF_MEMORY";
            }else if(operation=="debug_evaluate"){
                const char *kind=request["kind"]|"",*id=request["id"]|"",*channel=request["channel_id"]|"";
                if(!strcmp(kind,"inputs")){
                    state->inputsPrepared=false;invalidateDebugEvaluation();state->policyNext.set(state->policyStart);state->inspection.clear();
                    if(!refreshWorking())return "OUT_OF_MEMORY";
                    JsonDocument rootDocument{psramJsonAllocator()};JsonArray roots=rootDocument.to<JsonArray>();
                    JsonObjectConst functions=state->configuration["functions"];for(JsonPairConst function:functions)root(roots,function.key().c_str());
                    if(!evaluateDebugFunctions(state->working,roots,state->traces.as<JsonObject>(),true,state->overrides.as<JsonArrayConst>()))return "DEBUG_EVALUATION_FAILED";
                    ++state->revision;state->inputRevision=state->revision;state->inputsPrepared=true;
                }else if(!strcmp(kind,"policies")){
                    if(!state->inputsPrepared||state->inputRevision!=state->revision)return "DEBUG_INPUTS_STALE";
                    if(!evaluatePreparedControl())return "DEBUG_EVALUATION_FAILED";
                }else if(!strcmp(kind,"inspect_function")){
                    if(state->configuration["functions"][id].isNull())return "INVALID_DEBUG_TARGET";
                    JsonDocument image{psramJsonAllocator()},results{psramJsonAllocator()},rootDocument{psramJsonAllocator()};
                    if(!image.set(state->working))return "OUT_OF_MEMORY";
                    JsonArray roots=rootDocument.to<JsonArray>();root(roots,id);
                    if(!evaluateDebugFunctions(image,roots,results.to<JsonObject>()))return "DEBUG_EVALUATION_FAILED";
                    state->inspection["id"]=std::string(id);state->inspection["revision"]=state->revision;state->inspection["traces"].set(results);
                    if(state->inspection.overflowed())return "OUT_OF_MEMORY";
                }else{
                const bool pipeline=!strcmp(kind,"pipeline"),all=!strcmp(kind,"all")||pipeline,function=!strcmp(kind,"function"),event=!strcmp(kind,"event"),actuator=!strcmp(kind,"actuator");
                if(!all&&!function&&!event&&!actuator)return "INVALID_DEBUG_TARGET";
                if(function&&state->configuration["functions"][id].isNull())return "INVALID_DEBUG_TARGET";
                if(event&&state->configuration["events"][id].isNull())return "INVALID_DEBUG_TARGET";
                if(actuator&&!productCapabilityResolver().resolve(id,channel).isOperational())return "INVALID_DEBUG_TARGET";
                if(!refreshWorking())return "OUT_OF_MEMORY";
                JsonDocument rootsDoc{psramJsonAllocator()},shadows{psramJsonAllocator()};JsonArray roots=rootsDoc.to<JsonArray>();
                shadows.set(state->policyStart);
                if(all){for(JsonPairConst f:state->configuration["functions"].as<JsonObjectConst>())root(roots,f.key().c_str());}
                else if(function)root(roots,id);else if(event)eventRoot(roots,id);else policyRoots(roots,id,channel);
                if(!evaluateDebugFunctions(state->working,roots,state->traces.to<JsonObject>(),pipeline,state->overrides.as<JsonArrayConst>()))return "DEBUG_EVALUATION_FAILED";
                if(!function){
                    if(!evaluateDebugEvents(state->working))return "DEBUG_EVALUATION_FAILED";
                    overlay(state->working);
                    if(all)for(JsonPairConst e:state->configuration["events"].as<JsonObjectConst>())traceEvent(e.key().c_str());
                    else if(event)traceEvent(id);
                    else {auto settings=state->configuration["app_configuration"]["controls"][id]["inlineConfigurations"][channel];const char *flip=settings["flip_event"]|"",*flop=settings["flop_event"]|"";if(*flip)traceEvent(flip);if(*flop)traceEvent(flop);}
                    if(all){JsonObjectConst controls=state->configuration["app_configuration"]["controls"];for(JsonPairConst control:controls){JsonObjectConst channels=control.value()["channelPolicies"];for(JsonPairConst c:channels)tracePolicy(control.key().c_str(),c.key().c_str(),shadows.as<JsonObject>());}}
                    else if(actuator)tracePolicy(id,channel,shadows.as<JsonObject>());
                }
                if(state->working.overflowed()||state->traces.overflowed()||shadows.overflowed())return "OUT_OF_MEMORY";
                if(all)state->policyNext.set(shadows);
                else if(actuator){const String key=String("actuator:")+id+":"+channel;state->policyNext[key].set(shadows[key]);}
                state->inputsPrepared=pipeline;state->inputRevision=state->revision;
                if(pipeline&&!saveControlTraces())return "OUT_OF_MEMORY";
                }
            }else return "UNSUPPORTED_OPERATION";
        }
    }
    status(response);return nullptr;
}
}
