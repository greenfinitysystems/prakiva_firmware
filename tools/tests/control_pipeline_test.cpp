#include "scripting/prakiva_procedures.h"
#include "core/prakiva_debug.h"
#include "core/prakiva_ota.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <Arduino.h>
#include <ArduinoJson.h>
#include <cassert>
#include <chrono>
#include <vector>
#include "components/core/prakiva_sensor_driver.h"
#include "components/core/prakiva_actuator_driver.h"
#include "components/drivers/prakiva_resource_sensor_driver.h"
#include "core/prakiva_data_acquisition.h"
#include "core/prakiva_calibration_service.h"
#include "product/prakiva_product_runtime.h"
#include "product/prakiva_resource_manager.h"
#include "scripting/prakiva_functions.h"
#include "scheduler/prakiva_scheduler.h"
#include "scheduler/prakiva_curve_evaluators.h"

HostSerial Serial;bool hostAllocationFail=false;
static uint64_t tick=1000;static double nativeValue=10;static bool nativeValid=true;
static bool triggerMode=false;
static uint32_t cycleSeconds=1;static unsigned nativeReads=0,nativeServices=0;
static auto start=std::chrono::steady_clock::now();
uint32_t millis(){return tick;}
int64_t esp_timer_get_time(){return int64_t(tick)*1000+std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-start).count()%1000;}
class NativeSensor:public prakiva::ISensorDriver {
public:bool begin()override{return true;}prakiva::ComponentStatus status()const override{return prakiva::ComponentStatus::Ready;}
void update()override{++nativeServices;}
bool get(prakiva::SensorValue &value)override{++nativeReads;value.value.numericValue=String(nativeValue,3);value.value.valueType=prakiva::ValueType::Float64;value.valid=nativeValid;value.status=nativeValid?prakiva::MeasurementStatus::Ok:prakiva::MeasurementStatus::Error;value.timestamp=1800000000+tick/1000;value.unit="cm";return true;}
};
class Actuator:public prakiva::IActuatorDriver {
public:std::vector<double> commands;bool refreshNeeded=false,rejectNext=false;bool needsCommandRefresh()override{return refreshNeeded;}bool begin()override{return true;}prakiva::ComponentStatus status()const override{return prakiva::ComponentStatus::Ready;}
bool get(prakiva::NumericValue &value)override{value.numericValue=commands.empty()?String("0"):String(commands.back(),3);value.valueType=prakiva::ValueType::Float64;return true;}
bool set(const prakiva::NumericValue &value)override{if(rejectNext){rejectNext=false;return false;}commands.push_back(value.numericValue.toDouble());refreshNeeded=false;return true;}
};
namespace prakiva {
ComponentRegistry registry;CapabilityResolver resolver;ProductDefinition projections;CalibrationService calibration;HostResourceManager resourceManager;
JsonDocument saved;
struct Allocator:ArduinoJson::Allocator{void *allocate(size_t n)override{return malloc(n);}void deallocate(void *p)override{free(p);}void *reallocate(void *p,size_t n)override{return realloc(p,n);}};
ArduinoJson::Allocator *psramJsonAllocator(){static Allocator a;return &a;}
bool CalibrationService::correct(const String &id,const SensorValue &raw,SensorValue &out)const{out=raw;if(id=="native"&&raw.valid)out.value.numericValue=String(raw.value.numericValue.toDouble()+1,3);return true;}
bool getCurrentUnixTime(uint32_t &value){value=1800000000+tick/1000;return true;}int16_t getScheduleOffsetMinutes(){return 0;}
uint32_t controllerCycleSeconds(){return cycleSeconds;}
bool productRuntimeReady(){return true;}bool productComponentsReady(){return true;}bool productCapabilityResolverReady(){return true;}bool pendingConfigurationReboot(){return false;}
ComponentRegistry &productComponentRegistry(){return registry;}CapabilityResolver &productCapabilityResolver(){return resolver;}
const ProductDefinition &activeProductDefinition(){return projections;}
bool prepareUserComponentSpecification(JsonObjectConst,JsonDocument &product,String &){return product.set(projections.document.as<JsonObjectConst>());}
bool loadConfigurationJson(String &value,uint32_t &timestamp,String &,String &){value="";serializeJson(saved,value);timestamp=1800000000;return true;}
CapabilityChannelResolution CapabilityResolver::resolve(const char *id,const char *channel)const{
 CapabilityChannelResolution value;value.capabilityId=id;value.channelId=channel;value.componentId=id;value.component=registry.find(id);value.status=value.component?CapabilityResolutionStatus::Operational:CapabilityResolutionStatus::NotFound;
 value.kind=!strcmp(id,"relay")?"actuator":"sensor";value.declaredValueType=!strcmp(id,"relay")?(triggerMode?"trigger":"binary"):"analog";value.hasMinimum=value.hasMaximum=true;value.minimum=0;value.maximum=!strcmp(id,"relay")?1:1000;return value;
}
}
int main(){using namespace prakiva;
 assert(registry.registerFactory("Native",[]()->IComponent*{return new NativeSensor;}));assert(registry.registerFactory("Resource",[]()->IComponent*{return new ResourceSensorDriver;}));assert(registry.registerFactory("Actuator",[]()->IComponent*{return new Actuator;}));
 assert(registry.create("native","Native"));assert(registry.create("first","Resource"));assert(registry.create("second","Resource"));auto *actuator=static_cast<Actuator*>(registry.create("relay","Actuator"));assert(actuator&&registry.beginAll());
 assert(!deserializeJson(projections.document,R"({"components":[{"id":"native","driver":"Native","component_type":"sensor","unit":"cm"},{"id":"first","driver":"ResourceSensorDriver","component_type":"sensor","unit":"L"},{"id":"second","driver":"ResourceSensorDriver","component_type":"sensor","unit":"L"},{"id":"relay","driver":"Actuator","component_type":"binary_actuator"}]})"));
 {JsonDocument caps;deserializeJson(caps,R"({"capabilities":[{"id":"relay","kind":"actuator","channels":[{"id":"output","command":"state","binding":{"component_id":"relay"},"valueType":"binary","min":0,"max":1,"supportedPolicies":["threshold_rules","manual_binary","resource_value","binary_curve"]}]}]})");projections.document["capabilities"].set(caps["capabilities"]);}
 assert(!deserializeJson(saved,R"({"functions":{"downstream":{"source":"return {value=sensors.first.value*3}","returns":{"value":"float"},"sensor_dependencies":["first"]},"upstream":{"source":"return {value=sensors.native.value*2}","returns":{"value":"float"},"sensor_dependencies":["native"]}},"sensor_sources":{"first":{"resource_id":"function:upstream","return_field":"value"},"second":{"resource_id":"function:downstream","return_field":"value"}},"user_resources":{"incoming":{"returns":{"value":"float"}}},"app_configuration":{"controls":{"relay":{"channelPolicies":{"output":"threshold_rules"},"inlineConfigurations":{"output":{"resource_id":"incoming","return_field":"value","lowThreshold":10,"highThreshold":50,"lowAction":"off","highAction":"on","failure_mode":"safe","failure_grace_seconds":0,"safe_value":0}}}}}})"));
 auto *remoteSensor=registry.create("remote","Resource");assert(remoteSensor&&remoteSensor->begin());
 auto remoteDeclaration=projections.document["components"].as<JsonArray>().add<JsonObject>();remoteDeclaration["id"]="remote";remoteDeclaration["driver"]="ResourceSensorDriver";remoteDeclaration["component_type"]="sensor";
 saved["sensor_sources"]["remote"]["resource_id"]="incoming";saved["sensor_sources"]["remote"]["return_field"]="value";
 String error;assert(applyFunctionConfiguration(saved.as<JsonObjectConst>(),error));
 hostAllocationFail=true;assert(!data_acquisition.begin(registry));assert(!dataAcquisitionReady());
 SensorSnapshot unavailable;assert(!copySensorSnapshot(unavailable));updateDataAcquisition();
 hostAllocationFail=false;assert(data_acquisition.begin(registry));assert(scheduler.init());
 assert(sensorSnapshotRevision()==0);data_acquisition.get();assert(sensorSnapshotRevision()>0);const auto firstPublication=sensorSnapshotRevision();SensorSnapshotEntry reading;assert(copySensorSnapshotEntry("second",reading));assert(reading.reading.valid&&reading.reading.value.numericValue.toDouble()==66&&reading.freshnessKnown&&!reading.sampleId.isEmpty());
 ControlImageView borrowed;assert(borrowControlImage(borrowed));assert(borrowed.snapshot->imageId==controlImageId()&&borrowed.endpoints["incoming"]["value"]==3);
 hostAllocationFail=true;ControlImageView withoutAllocation;assert(borrowControlImage(withoutAllocation));assert(withoutAllocation.snapshot==borrowed.snapshot);hostAllocationFail=false;
 const String firstSample=reading.sampleId;SensorSnapshot frozen;JsonDocument endpoints;assert(copyControlImage(frozen,endpoints));assert(endpoints["incoming"]["value"]==3);const auto firstImage=frozen.imageId;
 assert(copySensorSnapshotEntry("remote",reading)&&reading.reading.value.numericValue.toDouble()==3);
 nativeValue=20;resourceManager.value=60;resourceManager.sequence=2;tick+=100;data_acquisition.get();assert(copySensorSnapshotEntry("native",reading)&&reading.reading.value.numericValue.toDouble()==11);
 assert(copySensorSnapshotEntry("second",reading)&&reading.reading.value.numericValue.toDouble()==66&&reading.sampleId==firstSample);
 assert(copySensorSnapshotEntry("remote",reading)&&reading.reading.value.numericValue.toDouble()==3);
 assert(copyControlImage(frozen,endpoints)&&frozen.imageId==firstImage&&endpoints["incoming"]["value"]==3);assert(sensorSnapshotRevision()==firstPublication);
 scheduler.step();assert(!actuator->commands.empty());assert(actuator->commands.back()==0); // Worker changed, but this cycle still uses the same frozen input.
 const auto count=actuator->commands.size();scheduler.step();assert(actuator->commands.size()==count);
 tick+=1000;data_acquisition.get();scheduler.step();assert(copySensorSnapshotEntry("second",reading)&&reading.reading.value.numericValue.toDouble()==126&&reading.sampleId!=firstSample);assert(actuator->commands.back()==1);
 assert(copyControlImage(frozen,endpoints)&&frozen.imageId!=firstImage&&endpoints["incoming"]["value"]==60);
 const auto copies=resourceManager.copies;for(int i=0;i<50;++i){tick+=2;data_acquisition.get();scheduler.step();}assert(resourceManager.copies==copies);
 // Preparation and allocation failure leave the current Lua image and outputs intact.
 JsonDocument candidate;candidate.set(saved);candidate["functions"]["upstream"]["source"]="return {value=999}";
 assert(prepareFunctionConfiguration(candidate.as<JsonObjectConst>(),error));discardPreparedFunctions();
 hostAllocationFail=true;assert(!prepareFunctionConfiguration(candidate.as<JsonObjectConst>(),error));assert(!scheduler.preparePolicies(candidate.as<JsonObjectConst>(),error));hostAllocationFail=false;
 tick+=1000;data_acquisition.get();assert(copySensorSnapshotEntry("second",reading)&&reading.reading.value.numericValue.toDouble()==126);
 // Input failure clears hysteresis, emits the safe command, preserves last-success diagnostics.
 nativeValid=false;resourceManager.valid=false;tick+=1000;data_acquisition.get();scheduler.step();assert(actuator->commands.back()==0);
 JsonDocument status;appendFunctionStatus(status.to<JsonObject>());assert(status["functions"][0]["state"]=="ERROR");assert(strstr(status["functions"][1]["error"]|"","sensors.native.value"));assert(status["functions"][0]["last_valid_values"]["value"]==126);
 nativeValid=true;resourceManager.valid=true;resourceManager.value=30;tick+=1000;data_acquisition.get();scheduler.step();assert(actuator->commands.back()==0); // In hysteresis band after recovery: remain safe.
 resourceManager.value=60;tick+=1000;data_acquisition.get();scheduler.step();assert(actuator->commands.back()==1);
 const auto delivered=actuator->commands.size();actuator->refreshNeeded=true;tick+=1000;data_acquisition.get();scheduler.step();assert(actuator->commands.size()==delivered+1&&actuator->commands.back()==1&&!actuator->refreshNeeded);
 const auto beforeCommit=actuator->commands.size();assert(prepareFunctionConfiguration(saved.as<JsonObjectConst>(),error));assert(scheduler.preparePolicies(saved.as<JsonObjectConst>(),error));commitPreparedFunctions();scheduler.commitPreparedPolicies();assert(actuator->commands.size()==beforeCommit);
 candidate.set(saved);candidate["app_configuration"]["controls"]["relay"]["channelPolicies"]["output"]="binary_curve";
 auto curve=candidate["app_configuration"]["controls"]["relay"]["inlineConfigurations"]["output"]["curve"].to<JsonObject>();curve["points"][0]["x"]=0;curve["points"][0]["y"]=1;curve["points"][1]["x"]=24;curve["points"][1]["y"]=1;
 assert(scheduler.preparePolicies(candidate.as<JsonObjectConst>(),error));scheduler.commitPreparedPolicies();actuator->rejectNext=true;
 tick+=1000;data_acquisition.get();scheduler.step();const auto rejected=actuator->commands.size();tick+=1000;data_acquisition.get();scheduler.step();assert(actuator->commands.size()==rejected+1&&actuator->commands.back()==1);
 tick+=1000;data_acquisition.get();scheduler.step();const auto stable=actuator->commands.size();actuator->refreshNeeded=true;tick+=1000;data_acquisition.get();scheduler.step();assert(actuator->commands.size()==stable+1&&actuator->commands.back()==1);
 curve["points"][1]["x"]=0;assert(!scheduler.preparePolicies(candidate.as<JsonObjectConst>(),error)); // Invalid replacement leaves the current runtime untouched.
 JsonDocument functionPolicy;functionPolicy.set(saved);
 auto command=functionPolicy["functions"]["command_only"].to<JsonObject>();command["source"]="if not status.endpoints.incoming.valid then return {command=0.0} end return {command=resources.incoming.value/100.0}";command["returns"]["command"]="float";command["resource_dependencies"].to<JsonArray>().add("incoming");
 functionPolicy["app_configuration"]["controls"]["relay"]["channelPolicies"]["output"]="resource_value";
 auto settings=functionPolicy["app_configuration"]["controls"]["relay"]["inlineConfigurations"]["output"].to<JsonObject>();settings["source"]["resource_id"]="function:command_only";settings["source"]["return_field"]="command";settings["safe_value"]=0;
 assert(prepareFunctionConfiguration(functionPolicy.as<JsonObjectConst>(),error));assert(scheduler.preparePolicies(functionPolicy.as<JsonObjectConst>(),error));commitPreparedFunctions();scheduler.commitPreparedPolicies();
 tick+=1000;data_acquisition.get();scheduler.step();double numeric=0;assert(readFunctionNumber("command_only","command",numeric)&&numeric==.6&&actuator->commands.back()==1);
 resourceManager.valid=false;tick+=1000;data_acquisition.get();scheduler.step();assert(readFunctionNumber("command_only","command",numeric)&&numeric==0&&actuator->commands.back()==0);
 numeric=7;assert(!readFunctionNumber("command_only","missing",numeric)&&numeric==7);
 JsonDocument analog;analog["minimum"]=0;analog["maximum"]=100;analog["points"][0]["x"]=0;analog["points"][1]["x"]=24;analog["points"][0]["y"]=0;analog["points"][1]["y"]=0;
 AnalogCurveEvaluator evaluator;EvaluatorState previous;SensorSnapshot inputs;inputs.datetime.valid=true;PolicyEvaluationContext context{inputs,0,JsonObjectConst()};
 auto result=evaluator.evaluate(analog.as<JsonVariantConst>(),context,previous);assert(result.valid&&result.hasOutcome);previous=result.nextState;
 for(int step=1;step<=4;++step){analog["points"][0]["y"]=step*.01;analog["points"][1]["y"]=step*.01;result=evaluator.evaluate(analog.as<JsonVariantConst>(),context,previous);assert(result.valid&&!result.hasOutcome);previous=result.nextState;}
 analog["points"][0]["y"]=.06;analog["points"][1]["y"]=.06;result=evaluator.evaluate(analog.as<JsonVariantConst>(),context,previous);assert(result.valid&&result.hasOutcome); // Small changes accumulate against the last emitted value.
 saved["functions"]["procedure_only"]["source"]="return {value=17}";saved["functions"]["procedure_only"]["returns"]["value"]="float";saved["procedures"]["reader"]["dependencies"].add("procedure_only");
 assert(applyFunctionConfiguration(saved.as<JsonObjectConst>(),error));tick+=1000;data_acquisition.get();double procedureValue=0;assert(readFunctionNumber("procedure_only","value",procedureValue)&&procedureValue==17);
 JsonDocument procedureConfig;auto procedure=procedureConfig["procedures"]["pulse"].to<JsonObject>();procedure["source"]="procedure.set('relay','output',1);procedure.wait(100)";procedure["max_run_ms"]=5000;
 auto target=procedure["channels"].to<JsonArray>().add<JsonObject>();target["capability_id"]="relay";target["channel_id"]="output";target["safe_value"]=0;
 for(const char *collection:{"dependencies","sensor_dependencies","resource_dependencies","actuator_dependencies"})procedure[collection].to<JsonArray>();
 assert(prepareProcedures(procedureConfig.as<JsonObjectConst>(),error));commitPreparedProcedures();uint32_t invocation=0;assert(!startProcedure("pulse",invocation));updateProcedures();assert(actuator->commands.back()==1);
 tick+=1000;data_acquisition.get();const auto ownedWrites=actuator->commands.size();scheduler.step();assert(actuator->commands.size()==ownedWrites);updateProcedures();updateProcedures();assert(!proceduresBusy()&&actuator->commands.back()==1);
 tick+=1000;data_acquisition.get();scheduler.step();assert(actuator->commands.size()>ownedWrites&&actuator->commands.back()==0);
 // An eight-second cycle holds every published native/derived value and sample
 // identity, even while background hardware servicing and API reads continue.
 cycleSeconds=8;assert(copySensorSnapshotEntry("native",reading));const auto heldNative=reading;
 assert(copySensorSnapshotEntry("second",reading));const auto heldDerived=reading;
 assert(copySensorSnapshotEntry("remote",reading));const auto heldEndpoint=reading;
 assert(copyControlImage(frozen,endpoints));const auto heldEpoch=frozen.datetime.unixTimestamp;
 const auto heldImage=controlImageId();const auto readsBefore=nativeReads,servicesBefore=nativeServices,copiesBefore=resourceManager.copies;
 nativeValue=30;resourceManager.valid=true;resourceManager.value=10;++resourceManager.sequence;
 for(int i=0;i<79;++i){tick+=100;data_acquisition.get();scheduler.step();
   assert(copySensorSnapshotEntry("native",reading)&&reading.reading.value.numericValue==heldNative.reading.value.numericValue&&reading.sampleId==heldNative.sampleId);
   assert(copySensorSnapshotEntry("second",reading)&&reading.reading.value.numericValue==heldDerived.reading.value.numericValue&&reading.sampleId==heldDerived.sampleId);
   assert(copySensorSnapshotEntry("remote",reading)&&reading.reading.valid==heldEndpoint.reading.valid&&reading.reading.value.numericValue==heldEndpoint.reading.value.numericValue&&reading.sampleId==heldEndpoint.sampleId);
   assert(controlImageId()==heldImage);
 }
 assert(nativeReads==readsBefore&&resourceManager.copies==copiesBefore&&nativeServices>=servicesBefore+79);
 SystemDateTimeValue liveClock;assert(copySnapshotDateTime(liveClock)&&liveClock.unixTimestamp>heldEpoch);
 assert(copyControlImage(frozen,endpoints)&&frozen.datetime.unixTimestamp==heldEpoch);
 resourceManager.at=uint32_t(tick); // A fresh incoming reply arrived just before this cycle.
 tick+=100;data_acquisition.get();assert(nativeReads==readsBefore+1&&controlImageId()!=heldImage);
 assert(copySensorSnapshotEntry("native",reading)&&reading.reading.value.numericValue.toDouble()==31&&reading.sampleId!=heldNative.sampleId);
 assert(copySensorSnapshotEntry("second",reading)&&reading.reading.value.numericValue.toDouble()==186&&reading.sampleId!=heldDerived.sampleId);
 assert(copyControlImage(frozen,endpoints)&&endpoints["incoming"]["value"]==10);
 assert(copySensorSnapshotEntry("remote",reading)&&reading.reading.valid&&reading.reading.value.numericValue.toDouble()==10);
 // Shorter/longer settings take effect against the last publication; no catch-up bursts.
 cycleSeconds=1;tick+=999;data_acquisition.get();assert(nativeReads==readsBefore+1);
 tick+=1;data_acquisition.get();assert(nativeReads==readsBefore+2);
 cycleSeconds=15;tick+=14999;data_acquisition.get();assert(nativeReads==readsBefore+2);
 tick+=1;data_acquisition.get();assert(nativeReads==readsBefore+3);
 cycleSeconds=8;tick=uint64_t(UINT32_MAX)-4000;data_acquisition.get();const auto rolloverReads=nativeReads;
 tick+=7999;data_acquisition.get();assert(nativeReads==rolloverReads);
 tick+=1;data_acquisition.get();assert(nativeReads==rolloverReads+1);
 const auto lateReads=nativeReads;tick+=24000;data_acquisition.get();data_acquisition.get();assert(nativeReads==lateReads+1);
 // One shared event image follows derived functions, then drives a latched channel policy.
 saved["functions"]["event_only"]["source"]="return {value=sensors.native.value}";saved["functions"]["event_only"]["returns"]["value"]="float";saved["functions"]["event_only"]["sensor_dependencies"].add("native");
 auto ev=saved["events"]["high"].to<JsonObject>();ev["kind"]="threshold";ev["condition"]="above";ev["threshold"]=50;ev["rearm"]=45;ev["fire_initial"]=true;ev["source"]["kind"]="function";ev["source"]["id"]="event_only";ev["source"]["field"]="value";
 auto low=saved["events"]["low"].to<JsonObject>();low.set(ev);low["condition"]="below";low["threshold"]=20;low["rearm"]=25;
 saved["app_configuration"]["controls"]["relay"]["channelPolicies"]["output"]="event_control";
 auto ec=saved["app_configuration"]["controls"]["relay"]["inlineConfigurations"]["output"].to<JsonObject>();ec["flip_event"]="high";ec["flop_event"]="low";ec["flip_value"]=1;ec["flop_value"]=0;ec["initial_value"]=0;
 cycleSeconds=1;nativeValue=60;assert(prepareFunctionConfiguration(saved.as<JsonObjectConst>(),error));assert(scheduler.preparePolicies(saved.as<JsonObjectConst>(),error));commitPreparedFunctions();scheduler.commitPreparedPolicies();
 tick+=1000;data_acquisition.get();scheduler.step();JsonDocument eventImage;assert(copyEventImage(eventImage)&&eventImage["high"]["flag"]==true&&actuator->commands.back()==1);
 nativeValue=40;tick+=1000;data_acquisition.get();scheduler.step();assert(copyEventImage(eventImage)&&eventImage["high"]["flag"]==false&&actuator->commands.back()==1);
 // Applying unrelated settings must not reset the latched desired value.
 assert(prepareFunctionConfiguration(saved.as<JsonObjectConst>(),error));assert(scheduler.preparePolicies(saved.as<JsonObjectConst>(),error));commitPreparedFunctions();scheduler.commitPreparedPolicies();tick+=1000;data_acquisition.get();scheduler.step();assert(actuator->commands.back()==1);
 nativeValue=10;tick+=1000;data_acquisition.get();scheduler.step();assert(copyEventImage(eventImage)&&eventImage["low"]["flag"]==true&&actuator->commands.back()==0);
 // Boolean event alone roots its complete function/sensor chain and repeats per CC.
 saved["functions"]["ready"]["source"]="return {ok=functions.event_only.value>50}";saved["functions"]["ready"]["returns"]["ok"]="bool";saved["functions"]["ready"]["dependencies"].add("event_only");
 saved["events"].clear();auto booleanEvent=saved["events"]["ready"].to<JsonObject>();booleanEvent["kind"]="function";booleanEvent["source"]["kind"]="function";booleanEvent["source"]["id"]="ready";booleanEvent["source"]["field"]="ok";ec["flip_event"]="ready";ec["flop_event"]="";
 assert(prepareFunctionConfiguration(saved.as<JsonObjectConst>(),error));assert(scheduler.preparePolicies(saved.as<JsonObjectConst>(),error));commitPreparedFunctions();scheduler.commitPreparedPolicies();
 for(int n=0;n<2;++n){nativeValue=60;tick+=1000;data_acquisition.get();scheduler.step();assert(copyEventImage(eventImage)&&eventImage["ready"]["flag"]==true&&actuator->commands.back()==1);}
 nativeValue=10;tick+=1000;data_acquisition.get();scheduler.step();assert(copyEventImage(eventImage)&&eventImage["ready"]["flag"]==false&&eventImage["ready"]["valid"]==true);
 saved["functions"]["ready"]["returns"]["ok"]="float";assert(!prepareFunctionConfiguration(saved.as<JsonObjectConst>(),error));saved["functions"]["ready"]["returns"]["ok"]="bool";
 // Simultaneous events resolve to flop. Trigger policies emit per occurrence, not per value change.
 saved["events"].clear();saved["events"]["beat"]["kind"]="cycles";saved["events"]["beat"]["every"]=1;saved["events"]["stop"].set(saved["events"]["beat"]);
 ec["flip_event"]="beat";ec["flop_event"]="stop";
 assert(prepareFunctionConfiguration(saved.as<JsonObjectConst>(),error));assert(scheduler.preparePolicies(saved.as<JsonObjectConst>(),error));commitPreparedFunctions();scheduler.commitPreparedPolicies();tick+=1000;data_acquisition.get();scheduler.step();assert(actuator->commands.back()==0);
 triggerMode=true;ec["flop_event"]="";saved["events"].remove("stop");saved["events"]["beat"]["every"]=2;
 assert(prepareFunctionConfiguration(saved.as<JsonObjectConst>(),error));assert(scheduler.preparePolicies(saved.as<JsonObjectConst>(),error));commitPreparedFunctions();scheduler.commitPreparedPolicies();
 auto requests=actuator->commands.size();tick+=1000;data_acquisition.get();scheduler.step();assert(actuator->commands.size()==requests);
 tick+=1000;data_acquisition.get();scheduler.step();assert(actuator->commands.size()==requests+1&&actuator->commands.back()==1);
 tick+=1000;data_acquisition.get();scheduler.step();assert(actuator->commands.size()==requests+1);
 actuator->rejectNext=true;tick+=1000;data_acquisition.get();scheduler.step();assert(actuator->commands.size()==requests+1);
 tick+=1000;data_acquisition.get();scheduler.step();assert(actuator->commands.size()==requests+1); // Rejected trigger is not retried.
 tick+=1000;data_acquisition.get();scheduler.step();assert(actuator->commands.size()==requests+2);

 // Exercise the actual controller debugger with production Lua, acquisition,
 // events and policy evaluators. Transport is the deterministic host substitute.
 triggerMode=false;nativeValue=10;nativeValid=true;
 deserializeJson(saved,R"({"functions":{"upstream":{"source":"return {value=sensors.native.value*2}","returns":{"value":"float"},"sensor_dependencies":["native"]},"final":{"source":"return {value=functions.upstream.value+1}","returns":{"value":"float"},"dependencies":["upstream"]}},"sensor_sources":{"first":{"resource_id":"function:upstream","return_field":"value"},"second":{"resource_id":"function:final","return_field":"value"}},"events":{"high":{"kind":"threshold","condition":"above","threshold":80,"rearm":70,"fire_initial":true,"source":{"kind":"function","id":"final","field":"value"}}},"app_configuration":{"controls":{"relay":{"channelPolicies":{"output":"event_control"},"inlineConfigurations":{"output":{"flip_event":"high","flop_event":"","flip_value":1,"flop_value":0,"initial_value":0}}}}})");
 saved["functions"]["via_sensor"]["source"]="return {value=sensors.first.value*3}";saved["functions"]["via_sensor"]["returns"]["value"]="float";saved["functions"]["via_sensor"]["sensor_dependencies"].add("first");
 JsonDocument out;deserializeJson(out,R"({"contract_version":2,"direction":"out","protocol":"http-get","endpoint_uri":"http://example.test/value","arguments":{"distance":"float"},"returns":{"value":"float"},"request":{"sensor_mappings":[{"component_id":"native","field":"distance","include":true}]}})");out["request"]["additional_json"]["note"]="fixed";saved["user_resources"]["fetch"].set(out);
 saved["sensor_sources"]["remote"]["resource_id"]="fetch";saved["sensor_sources"]["remote"]["return_field"]="value";
 assert(prepareFunctionConfiguration(saved.as<JsonObjectConst>(),error));assert(scheduler.preparePolicies(saved.as<JsonObjectConst>(),error));commitPreparedFunctions();scheduler.commitPreparedPolicies();
 tick+=1000;data_acquisition.get();scheduler.step();
 JsonDocument productionBefore;assert(copyScriptImage(productionBefore));String productionText;serializeJson(productionBefore,productionText);
 const auto writesBefore=actuator->commands.size();const auto debugReadsBefore=nativeReads,submitsBefore=resourceManager.submissions;
 JsonDocument request,response;
 auto call=[&](const char *operation)->const char*{response.clear();return debugOperation(operation,request.as<JsonObjectConst>(),response.to<JsonObject>());};
 resourceManager.busy=true;assert(!strcmp(call("enter_debug"),"ENDPOINT_BUSY")&&!debugActive());resourceManager.busy=false;
 assert(!call("enter_debug")&&debugActive()&&resourceManager.paused&&response["state"]=="FROZEN");
 assert(response["traces"].is<JsonObject>()&&response["traces"].size()==0);
 {String wire;serializeJson(response,wire);JsonDocument parsed;assert(!deserializeJson(parsed,wire));assert(parsed["traces"].is<JsonObject>()&&parsed["overrides"].is<JsonArray>()&&parsed["image"].is<JsonObject>()&&parsed["baseline"].is<JsonObject>());}

 auto revision=response["revision"].as<uint32_t>();
 request["revision"]=revision;request["collection"]="sensors";request["id"]="native";request["field"]="value";request["value"]=50;
 assert(!call("debug_override"));assert(response["traces"].is<JsonObject>());revision=response["revision"].as<uint32_t>();
 assert(response["image"]["sensors"]["native"]["value"]==50&&response["baseline"]["sensors"]["native"]["value"]==11);
 assert(!strcmp(call("debug_override"),"DEBUG_REVISION_CONFLICT"));
 request.clear();request["revision"]=revision;request["kind"]="policies";assert(!strcmp(call("debug_evaluate"),"DEBUG_INPUTS_STALE"));
 request.clear();request["revision"]=revision;request["kind"]="function";request["id"]="final";
 assert(!call("debug_evaluate"));assert(response["image"]["functions"]["final"]["value"]==101);
 assert(response["traces"]["function:upstream"]["inputs"]["sensors.native.value"]==50);
 assert(response["traces"]["function:final"]["inputs"]["functions.upstream.value"]==100);
 assert(response["image"]["sensors"]["first"]["value"]==22); // Frozen derived sensor is a terminal input.
 assert(nativeReads==debugReadsBefore&&resourceManager.submissions==submitsBefore&&actuator->commands.size()==writesBefore);
 request["kind"]="pipeline";assert(!call("debug_evaluate"));
 assert(response["image"]["sensors"]["native"]["value"]==50&&response["image"]["sensors"]["first"]["value"]==100&&response["image"]["sensors"]["second"]["value"]==101);
 assert(response["image"]["functions"]["via_sensor"]["value"]==300&&response["baseline"]["sensors"]["first"]["value"]==22);
 assert(nativeReads==debugReadsBefore&&resourceManager.submissions==submitsBefore&&actuator->commands.size()==writesBefore);

 // Input preparation and control evaluation are distinct, revision-bound phases.
 request["kind"]="inputs";assert(!call("debug_evaluate"));revision=response["revision"].as<uint32_t>();
 assert(response["inputs_ready"]==true&&response["policies_ready"]==false&&response["control_revision"]!=revision);
 assert(response["traces"]["actuator:relay:output"].isNull()&&response["control_traces"]["actuator:relay:output"]["outputs"]["command"]==1);
 String preparedFunctions;serializeJson(response["image"]["functions"],preparedFunctions);
 request["revision"]=revision;request["kind"]="policies";assert(!call("debug_evaluate"));
 String afterPolicyFunctions;serializeJson(response["image"]["functions"],afterPolicyFunctions);assert(preparedFunctions==afterPolicyFunctions);
 assert(response["policies_ready"]==true&&response["control_revision"]==revision);
 request["kind"]="inspect_function";request["id"]="final";assert(!call("debug_evaluate"));assert(response["policies_ready"]==true&&response["inspection"]["id"]=="final");
 String afterInspection;serializeJson(response["image"]["functions"],afterInspection);assert(afterInspection==preparedFunctions);
 request.clear();request["revision"]=revision;request["collection"]="events";request["id"]="high";request["field"]="flag";request["value"]=true;
 assert(!call("debug_override"));revision=response["revision"].as<uint32_t>();assert(response["inputs_ready"]==true&&response["policies_ready"]==false);
 assert(response["image"]["sensors"]["first"]["value"]==100&&response["control_traces"]["actuator:relay:output"]["outputs"]["command"]==1);
 request.clear();request["revision"]=revision;request["kind"]="policies";assert(!call("debug_evaluate")&&response["policies_ready"]==true);
 request["kind"]="actuator";request["id"]="relay";request["channel_id"]="output";
 assert(!call("debug_evaluate"));assert(response["traces"]["actuator:relay:output"]["outputs"]["command"]==1);
 assert(response["traces"]["event:high"]["outputs"]["flag"]==true);
 request.clear();request["revision"]=revision;request["collection"]="events";request["id"]="high";request["field"]="flag";request["value"]=false;
 assert(!call("debug_override"));assert(response["traces"].is<JsonObject>());revision=response["revision"].as<uint32_t>();
 request.clear();request["revision"]=revision;request["kind"]="actuator";request["id"]="relay";request["channel_id"]="output";
 assert(!call("debug_evaluate"));assert(response["image"]["events"]["high"]["flag"]==false&&response["traces"]["actuator:relay:output"]["outputs"]["command"]==0);
 JsonDocument productionAfter;assert(copyScriptImage(productionAfter));String after;serializeJson(productionAfter,after);assert(after==productionText);
 assert(nativeReads==debugReadsBefore&&actuator->commands.size()==writesBefore);
 nativeValue=50;request.clear();request["revision"]=revision;assert(!call("debug_acquire")&&response["state"]=="ACQUIRING");updateDebug();assert(!call("get_debug")&&response["state"]=="FROZEN"&&response["cycle"]==2);
 assert(nativeReads>debugReadsBefore&&response["overrides"].size()==0&&actuator->commands.size()==writesBefore);
 assert(response["baseline"]["events"]["high"]["flag"]==false); // Debug rearm state advances only at the next acquisition.
 // A deliberate OUT call uses frozen/edited mappings, never a live acquisition.
 revision=response["revision"].as<uint32_t>();request.clear();request["revision"]=revision;request["collection"]="sensors";request["id"]="native";request["field"]="value";request["value"]=42;assert(!call("debug_override"));revision=response["revision"].as<uint32_t>();
 request.clear();request["revision"]=revision;request["id"]="fetch";const auto beforeFetchReads=nativeReads;assert(!call("debug_fetch")&&response["state"]=="ACQUIRING");
 JsonDocument frozenRequest;assert(!deserializeJson(frozenRequest,resourceManager.lastArguments));assert(frozenRequest["additional_json"]["distance"]==42&&frozenRequest["additional_json"]["note"]=="fixed"&&frozenRequest["sensor_mappings"].size()==0);
 resourceManager.value=77;updateDebug();assert(!call("get_debug")&&response["image"]["resources"]["fetch"]["value"]==77&&nativeReads==beforeFetchReads);
 revision=response["revision"].as<uint32_t>();request.clear();request["revision"]=revision;request["kind"]="pipeline";assert(!call("debug_evaluate"));assert(response["image"]["sensors"]["remote"]["value"]==77);
 assert(actuator->commands.size()==writesBefore);
 assert(!call("exit_debug")&&!debugActive()&&!resourceManager.paused);
 // Exit forces a fresh acquisition even before the normal cadence deadline.
 auto lastReads=nativeReads;data_acquisition.get();assert(nativeReads>lastReads);
 request.clear();assert(!call("enter_debug"));tick+=300001;updateDebug();assert(!debugActive()&&!resourceManager.paused);
 assert(!strcmp(call("debug_evaluate"),"DEBUG_NOT_ACTIVE"));
 puts("Debugger passed: idle admission, revision guards, immutable baseline/production image, recursive Lua reads, frozen derived sensors, forced events, policy command previews without dispatch, explicit acquisition, exit and lease expiry.");
 // IN response functions are snapshot roots even without any sensor consumer.
 saved["functions"].clear();saved.remove("events");saved.remove("procedures");saved.remove("sensor_sources");saved.remove("app_configuration");
 saved["functions"]["ble_reply"]["source"]="return {temperature=23.5, humidity=46.0}";
 saved["functions"]["ble_reply"]["returns"]["temperature"]="float";saved["functions"]["ble_reply"]["returns"]["humidity"]="float";
 saved["user_resources"]["ble_feed"]["response_function"]="ble_reply";
 assert(prepareFunctionConfiguration(saved.as<JsonObjectConst>(),error));commitPreparedFunctions();
 tick+=1000;data_acquisition.get();JsonDocument reply;const auto readsBeforeReply=nativeReads;
 assert(copyFunctionResult("ble_reply",reply));assert(reply["temperature"]==23.5);assert(reply["humidity"]==46.0);
 assert(copyFunctionResult("ble_reply",reply));assert(nativeReads==readsBeforeReply);assert(!copyFunctionResult("missing",reply));
 puts("IN reply snapshot root: unused function evaluated per acquisition; repeated reply reads do not acquire.");
 puts("Production control pipeline passed: coherent 1/8/15-second snapshots, ordered derived/event inputs, event-only function execution roots, latched commands and Apply preservation, independent hardware servicing and safe recovery.");
}

namespace prakiva { OtaInterlockPhase otaInterlockPhase(){return OtaInterlockPhase::Normal;}

}
