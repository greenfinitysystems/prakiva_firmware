#ifdef NDEBUG
#undef NDEBUG
#endif
#include <Arduino.h>
#include <ArduinoJson.h>
#include <cassert>
#include <fstream>
#include <sstream>
#include "scripting/prakiva_procedures.h"
#include "scripting/prakiva_native_procedure.h"
#include "product/prakiva_product_procedures.h"
#include "product/prakiva_product_runtime.h"
#include "product/prakiva_actuator_dispatcher.h"
#include "components/core/prakiva_actuator_driver.h"
#include "core/prakiva_ota.h"
#include "components/drivers/prakiva_procedure_actuator_driver.h"
#include "product/prakiva_resource_manager.h"
HostSerial Serial;bool hostAllocationFail=false;static uint64_t tick=1000000;
static unsigned nativeMode=0,resolutionCalls=0;
struct NativeState{unsigned step,cancel;};
prakiva::NativeProcedureStep nativePulse(prakiva::NativeProcedureContext &context,NativeState &state){
 using Result=prakiva::NativeProcedureStep;
 assert(!context.stopping());
 assert(context.read("sensors","undeclared").isNull());assert(!context.set("missing","output",1));
 if(nativeMode==1){tick+=3000;return Result::wait(100);}
 if(nativeMode==2)return Result::fail("Native test failure");
 if(nativeMode==3){const char *error=context.invoke("signal","{\"flag\":false}");return error?Result::fail(error):Result::complete();}
 if(state.step++==0){assert(context.set("pump","output",1));return Result::wait(100);}
 auto sensor=context.read("sensors","probe");assert(!sensor.isNull());assert(context.set("pump","output",sensor["value"].as<double>()));return Result::complete();
}
prakiva::NativeProcedureStep stopNative(prakiva::NativeProcedureContext &context,NativeState &state){
 assert(context.stopping());if(state.cancel++==0)return prakiva::NativeProcedureStep::wait(50);return prakiva::NativeProcedureStep::complete();
}
uint32_t millis(){return uint32_t(tick/1000);}int64_t esp_timer_get_time(){return tick;}
struct Driver:prakiva::IActuatorDriver {double value=0;bool reject=false;unsigned writes=0;bool begin()override{return true;}prakiva::ComponentStatus status()const override{return prakiva::ComponentStatus::Ready;}bool get(prakiva::NumericValue &out)override{out.numericValue=String(value,3);out.valueType=prakiva::ValueType::Float64;return true;}bool set(const prakiva::NumericValue &in)override{if(reject)return false;value=in.numericValue.toDouble();++writes;return true;}} driver;
namespace prakiva {
ProductDefinition definition;JsonDocument &product=definition.document;JsonDocument image;
const ProductDefinition &activeProductDefinition(){return definition;}bool reboot=false;OtaInterlockPhase phase=OtaInterlockPhase::Normal;CapabilityResolver resolver;
HostResourceManager resourceManager;
struct Allocator:ArduinoJson::Allocator {void *allocate(size_t n)override{return hostAllocationFail?nullptr:malloc(n);}void *reallocate(void *p,size_t n)override{return hostAllocationFail?nullptr:realloc(p,n);}void deallocate(void *p)override{free(p);}};
ArduinoJson::Allocator *psramJsonAllocator(){static Allocator a;return &a;}
bool prepareUserComponentSpecification(JsonObjectConst,JsonDocument &out,String &){return out.set(product);}
bool copyScriptImage(JsonDocument &out){return out.set(image);}
bool pendingConfigurationReboot(){return reboot;}OtaInterlockPhase otaInterlockPhase(){return phase;}
bool loadConfigurationJson(String &,uint32_t &,String &code,String &){code="CONFIGURATION_NOT_FOUND";return false;}
CapabilityResolver &productCapabilityResolver(){return resolver;}
CapabilityChannelResolution CapabilityResolver::resolve(const char *cap,const char *channel)const{++resolutionCalls;CapabilityChannelResolution r;r.capabilityId=cap;r.channelId=channel;r.componentId=(!strcmp(cap,"alias")&&product["components"].size()==2)?"alias_driver":"pump_driver";r.kind="actuator";r.declaredValueType="analog";r.status=CapabilityResolutionStatus::Operational;r.component=&driver;r.hasMinimum=r.hasMaximum=true;r.minimum=0;r.maximum=100;return r;}
}
int main(){using namespace prakiva;
 assert(registerProductProcedures());
 static const auto native=nativeProcedure<NativeState,nativePulse,stopNative>("native_test");assert(registerNativeProcedure(native));assert(registerNativeProcedure(native));
 static const auto duplicate=nativeProcedure<NativeState,nativePulse>("native_test");assert(!registerNativeProcedure(duplicate));
 assert(!deserializeJson(product,R"JSON({"components":[{"id":"probe","component_type":"sensor"}],"capabilities":[{"id":"pump","kind":"actuator","channels":[{"id":"output","command":"state","binding":{"component_id":"pump_driver"}}]}]})JSON"));
 image["sensors"]["probe"]["value"]=1;
 JsonDocument config;assert(!deserializeJson(config,R"JSON({"procedures":{"pulse":{"source":"ctrl.set('pump','output',1); ctrl.wait(100); ctrl.set('pump','output',0)","max_run_ms":5000,"channels":[{"capability_id":"pump","channel_id":"output","safe_value":0,"completion_value":0}],"dependencies":[],"sensor_dependencies":["probe"],"resource_dependencies":[],"actuator_dependencies":[]}}})JSON"));String error;uint32_t invocation=0;
 hostAllocationFail=true;assert(!prepareProcedures(config.as<JsonObjectConst>(),error));hostAllocationFail=false;
 auto install=[&]{assert(prepareProcedures(config.as<JsonObjectConst>(),error));commitPreparedProcedures();};install();
 assert(!startProcedure("pulse",invocation)&&invocation==1);assert(proceduresBusy());assert(!prepareProcedures(config.as<JsonObjectConst>(),error));
 resolutionCalls=0;assert(!procedureCommandAllowed("pump","output",0));assert(resolutionCalls==0);assert(!strcmp(startProcedure("pulse",invocation),"PROCEDURE_BUSY"));
 updateProcedures();assert(driver.value==100);auto resolved=resolver.resolve("pump","output");NumericValue command;command.numericValue="0.5";command.valueType=ValueType::Float64;assert(!dispatchActuatorCommand(resolved,command));
 tick+=99000;updateProcedures();assert(driver.value==100);tick+=1000;updateProcedures();updateProcedures();assert(!proceduresBusy()&&driver.value==0);
 assert(procedureNeedsRefresh("pump","output"));assert(dispatchActuatorCommand(resolved,command)&&driver.value==50);assert(!procedureNeedsRefresh("pump","output"));
 // Aliases share driver ownership; acquisition is all-or-nothing.
 auto alias=product["capabilities"].as<JsonArray>().add<JsonObject>();alias.set(product["capabilities"][0]);alias["id"]="alias";
 config["procedures"]["other"].set(config["procedures"]["pulse"]);config["procedures"]["other"]["channels"][0]["capability_id"]="alias";
 install();assert(!startProcedure("pulse",invocation));assert(!strcmp(startProcedure("other",invocation),"CHANNEL_BUSY"));
 resolutionCalls=0;assert(!procedureCommandAllowed("alias","output",0));assert(resolutionCalls==1);assert(cancelProcedure("pulse"));updateProcedures();assert(!proceduresBusy());
 assert(!startProcedure("other",invocation));assert(cancelProcedure("other"));updateProcedures();config["procedures"].remove("other");
 // A cached Lua object resolves against the next frozen image after a wait.
 config["procedures"]["pulse"]["source"]="local sample=sensors.probe; ctrl.wait(100); ctrl.set('pump','output',sample.value)";
 config["procedures"]["pulse"]["channels"][0].remove("completion_value");install();assert(!startProcedure("pulse",invocation));updateProcedures();image["sensors"]["probe"]["value"]=0.25;tick+=100000;updateProcedures();updateProcedures();assert(driver.value==25&&!proceduresBusy());
 // Timeout is checked while sleeping, not only when the wait expires.
 config["procedures"]["pulse"]["source"]="ctrl.set('pump','output',1);ctrl.wait(10000)";config["procedures"]["pulse"]["max_run_ms"]=1000;install();assert(!startProcedure("pulse",invocation));updateProcedures();tick+=1000000;updateProcedures();assert(driver.value==0&&!proceduresBusy());
 // Errors/infinite loops cannot monopolize the scheduler and clean up safely.
 for(const char *source:{"ctrl.set('pump','output',1);while true do end","ctrl.set('pump','output','1')","ctrl.wait('100')","ctrl.set('pump','output',1);return 123","ctrl.set('pump','output',1);ctrl.set('other','output',1)","ctrl.set('pump','output',1);return sensors.missing.value"}){
   config["procedures"]["pulse"]["source"]=source;install();assert(!startProcedure("pulse",invocation));updateProcedures();updateProcedures();assert(!proceduresBusy()&&driver.value==0);
 }
 // Cancellation retains ownership when safe dispatch is rejected, then releases after acceptance.
 config["procedures"]["pulse"]["source"]="ctrl.set('pump','output',1);ctrl.wait(10000)";install();assert(!startProcedure("pulse",invocation));updateProcedures();driver.reject=true;assert(cancelProcedure("pulse"));updateProcedures();assert(proceduresBusy()&&!procedureCommandAllowed("pump","output",0));driver.reject=false;tick+=100000;updateProcedures();assert(!proceduresBusy()&&driver.value==0);
 phase=OtaInterlockPhase::Transfer;assert(!strcmp(startProcedure("pulse",invocation),"OTA_BUSY"));phase=OtaInterlockPhase::Normal;reboot=true;assert(!strcmp(startProcedure("pulse",invocation),"REBOOT_REQUIRED"));reboot=false;
 config["procedures"]["pulse"]["channels"][0]["safe_value"]=2;assert(!prepareProcedures(config.as<JsonObjectConst>(),error));config["procedures"]["pulse"]["channels"][0]["safe_value"]=0;
 config["procedures"]["pulse"]["dependencies"].add("missing");assert(!prepareProcedures(config.as<JsonObjectConst>(),error));
 // OUT actions are explicit, typed scalar JSON; busy requests are not retried.
 config["procedures"]["pulse"]["dependencies"].to<JsonArray>();config["user_resources"]["signal"]["direction"]="out";
 config["procedures"]["pulse"]["endpoint_actions"].add("signal");
 config["procedures"]["pulse"]["source"]=R"LUA(local ok,reason=ctrl.invoke("signal",{flag=false,value=0,text="a\"b\\c\n"});if not ok then ctrl.fail(reason) end)LUA";
 install();assert(!startProcedure("pulse",invocation));updateProcedures();updateProcedures();assert(!proceduresBusy()&&resourceManager.submissions==1);
 JsonDocument arguments;assert(!deserializeJson(arguments,resourceManager.lastArguments));assert(arguments["flag"]==false&&arguments["value"]==0);assert(arguments["text"]=="a\"b\\c\n");
 resourceManager.busy=true;assert(!startProcedure("pulse",invocation));updateProcedures();updateProcedures();assert(!proceduresBusy()&&resourceManager.submissions==1&&driver.value==0);resourceManager.busy=false;
 config["remote_actuators"]["bound"]["resource_id"]="signal";assert(!prepareProcedures(config.as<JsonObjectConst>(),error));config.remove("remote_actuators");
 config["user_resources"]["signal"]["direction"]="in";assert(!prepareProcedures(config.as<JsonObjectConst>(),error));config["user_resources"]["signal"]["direction"]="out";
 config["procedures"]["pulse"]["endpoint_actions"].to<JsonArray>();
 ProcedureActuatorDriver trigger;trigger.configure("pulse");assert(trigger.begin());assert(trigger.setState(true));NumericValue triggerState;assert(trigger.get(triggerState)&&triggerState.numericValue=="1");assert(!trigger.setState(true));assert(trigger.setState(false));updateProcedures();assert(trigger.get(triggerState)&&triggerState.numericValue=="0");
 // Four concurrent wait-only procedures are bounded; busy requests are never queued.
 config["procedures"]["pulse"]["dependencies"].to<JsonArray>();JsonDocument many;
 for(int i=0;i<5;++i){char id[16];snprintf(id,sizeof(id),"job%d",i);many["procedures"][id].set(config["procedures"]["pulse"]);many["procedures"][id]["channels"].to<JsonArray>();many["procedures"][id]["source"]="procedure.wait(500)";}
 config.set(many);install();for(int i=0;i<4;++i){char id[16];snprintf(id,sizeof(id),"job%d",i);assert(!startProcedure(id,invocation));}
 assert(!strcmp(startProcedure("job4",invocation),"PROCEDURE_BUSY"));
 for(int i=0;i<4;++i){char id[16];snprintf(id,sizeof(id),"job%d",i);assert(cancelProcedure(id));}updateProcedures();assert(!proceduresBusy());
 // Both implementations share admission, permissions, ownership and cleanup.
 config.clear();auto lua=config["procedures"]["lua"].to<JsonObject>();lua["source"]="ctrl.wait(100)";lua["max_run_ms"]=5000;
 auto owned=lua["channels"].to<JsonArray>().add<JsonObject>();owned["capability_id"]="pump";owned["channel_id"]="output";owned["safe_value"]=0;owned["completion_value"]=0;
 for(const char *collection:{"dependencies","sensor_dependencies","resource_dependencies","actuator_dependencies","endpoint_actions"})lua[collection].to<JsonArray>();
 auto nativeDefinition=product["procedures"]["native"].to<JsonObject>();nativeDefinition.set(lua);nativeDefinition.remove("source");nativeDefinition["implementation"]="native";nativeDefinition["entry_point"]="native_test";nativeDefinition["sensor_dependencies"].add("probe");
 install();assert(!startProcedure("native",invocation));assert(!strcmp(startProcedure("lua",invocation),"CHANNEL_BUSY"));updateProcedures();assert(driver.value==100);
 image["sensors"]["probe"]["value"]=.25;tick+=100000;updateProcedures();assert(driver.value==25);updateProcedures();assert(!proceduresBusy()&&driver.value==0);
 JsonDocument nativeStatus;appendProcedures(nativeStatus.to<JsonObject>());assert(nativeStatus["procedures"][0]["implementation"]=="native"&&nativeStatus["procedures"][0]["heap_bytes"]==0&&nativeStatus["procedures"][0]["state"]=="COMPLETED");
 assert(!startProcedure("native",invocation));updateProcedures();assert(driver.value==100);assert(cancelProcedure("native"));updateProcedures();assert(proceduresBusy());
 driver.reject=true;tick+=100000;updateProcedures();assert(proceduresBusy()&&!procedureCommandAllowed("pump","output",0));driver.reject=false;tick+=100000;updateProcedures();assert(!proceduresBusy()&&driver.value==0);
 nativeMode=1;assert(!startProcedure("native",invocation));updateProcedures();updateProcedures();tick+=100000;updateProcedures();assert(!proceduresBusy()&&driver.value==0);nativeMode=0;
 nativeStatus.clear();appendProcedures(nativeStatus.to<JsonObject>());assert(nativeStatus["procedures"][0]["state"]=="FAILED"&&nativeStatus["procedures"][0]["max_step_us"].as<unsigned>()>=3000);
 config["procedures"]["native"].set(lua);assert(!prepareProcedures(config.as<JsonObjectConst>(),error));config["procedures"].remove("native");
 config["procedures"]["lua"]["implementation"]="native";assert(!prepareProcedures(config.as<JsonObjectConst>(),error));config["procedures"]["lua"].remove("implementation");
 nativeDefinition["entry_point"]="missing";assert(!prepareProcedures(config.as<JsonObjectConst>(),error));nativeDefinition["entry_point"]="native_test";
 hostAllocationFail=true;assert(!prepareProcedures(config.as<JsonObjectConst>(),error));hostAllocationFail=false;assert(!startProcedure("native",invocation));assert(cancelProcedure("native"));updateProcedures();tick+=100000;updateProcedures();assert(!proceduresBusy());
 config["user_resources"]["signal"]["direction"]="out";nativeDefinition["endpoint_actions"].add("signal");nativeMode=3;install();const auto submitted=resourceManager.submissions;assert(!startProcedure("native",invocation));updateProcedures();updateProcedures();assert(!proceduresBusy()&&resourceManager.submissions==submitted+1);nativeMode=0;
 product.remove("procedures");
 // The documented heater example against the actual expanded product metadata.
 std::ifstream specification(".pio/test-product-spec.expanded.json");std::stringstream bytes;bytes<<specification.rdbuf();assert(!deserializeJson(product,bytes.str()));
 assert(!deserializeJson(config,R"JSON({"procedures":{"blink":{"source":"for i=1,2 do ctrl.set('heater','output',1.0); ctrl.wait(500); ctrl.set('heater','output',0.0); ctrl.wait(500) end","channels":[{"capability_id":"heater","channel_id":"output","safe_value":0,"completion_value":0}],"max_run_ms":5000,"dependencies":[],"sensor_dependencies":[],"resource_dependencies":[],"actuator_dependencies":[]}}})JSON"));
 install();assert(!startProcedure("blink",invocation));updateProcedures();assert(driver.value>0);
 tick+=500000;updateProcedures();assert(driver.value==0);
 tick+=500000;updateProcedures();assert(driver.value>0);
 tick+=500000;updateProcedures();assert(driver.value==0);
 tick+=500000;updateProcedures();updateProcedures();assert(!proceduresBusy()&&driver.value==0);
 config.remove("procedures");install();config["procedures"].to<JsonObject>();install();
 assert(!startProcedure("operation_test",invocation));updateProcedures();assert(procedureRunning("operation_test"));tick+=10000000;updateProcedures();updateProcedures();assert(!procedureRunning("operation_test"));
 // Distinct component IDs sharing a GPIO still share procedure ownership/refresh.
 assert(!deserializeJson(product,R"JSON({"components":[{"id":"pump_driver","resources":{"output":"gpio_16"}},{"id":"alias_driver","resources":{"output":"gpio_16"}}],"capabilities":[{"id":"pump","kind":"actuator","channels":[{"id":"output","command":"state","binding":{"component_id":"pump_driver"}}]},{"id":"alias","kind":"actuator","channels":[{"id":"output","command":"state","binding":{"component_id":"alias_driver"}}]}]})JSON"));
 assert(!deserializeJson(config,R"JSON({"procedures":{"pulse":{"source":"ctrl.wait(1000)","channels":[{"capability_id":"pump","channel_id":"output","safe_value":0,"completion_value":0}],"max_run_ms":5000,"dependencies":[],"sensor_dependencies":[],"resource_dependencies":[],"actuator_dependencies":[]}}})JSON"));
 config["procedures"]["other"].set(config["procedures"]["pulse"]);config["procedures"]["other"]["channels"][0]["capability_id"]="alias";
 install();assert(!startProcedure("pulse",invocation));assert(!strcmp(startProcedure("other",invocation),"CHANNEL_BUSY"));
 resolutionCalls=0;assert(!procedureCommandAllowed("alias","output",0));assert(resolutionCalls==1);
 assert(cancelProcedure("pulse"));updateProcedures();assert(!proceduresBusy());assert(procedureNeedsRefresh("alias","output"));
 assert(dispatchActuatorCommand(resolver.resolve("alias","output"),command));assert(!procedureNeedsRefresh("pump","output"));
 puts("Procedure GPIO aliases passed: distinct components share ownership, one lazy resolution, and accepted commands clear alias refresh.");
 puts("Procedures: real Lua/dispatcher ownership, nonblocking waits, refreshed snapshots, reassertion, timeout, budget/error/return guards, safe cancellation retry, OUT argument escaping/busy admission and OTA/reboot admission passed. Mixed Lua/native ownership, snapshots, cancellation retries, callback budget, OUT permissions, protected built-ins, actual product heater blink and migrated native operation passed.");
}
