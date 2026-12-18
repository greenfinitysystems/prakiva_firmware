#ifdef NDEBUG
#undef NDEBUG
#endif
#include "product/prakiva_resource_manager.h"
#include "product/prakiva_endpoint_contract.h"
#include "components/core/prakiva_remote_http_transport.h"
#include "transports/prakiva_endpoint_transport.h"
#include <cassert>
#include <vector>
#include <stdexcept>
#include <string>
HostSerial Serial;bool hostAllocationFail=false;
namespace {
uint32_t tick=0,notifyCount=0;bool ota=false;prakiva::ResourceManager *disconnectDuringRequest=nullptr;
struct StopWorker{};
struct Task {void(*fn)(void*);void *context;};
std::vector<Task> tasks;
struct Request {uint32_t time;std::string url,args,settings;};
std::vector<Request> requests;
String httpBody="{\"value\":12.5,\"ready\":false}";
int httpCode=200;
void runOne(size_t index){notifyCount=0;try{tasks[index].fn(tasks[index].context);}catch(const StopWorker&){} }
}
uint32_t millis(){return tick;}
uint32_t ulTaskNotifyTake(int,uint32_t){if(notifyCount++)throw StopWorker{};return 1;}
int xTaskCreatePinnedToCore(void(*fn)(void*),const char*,uint32_t,void *context,int,TaskHandle_t *handle,int){tasks.push_back({fn,context});*handle=reinterpret_cast<void*>(tasks.size());return pdPASS;}
namespace prakiva {
class Allocator:public ArduinoJson::Allocator {public:void *allocate(size_t n)override{return malloc(n);}void deallocate(void *p)override{free(p);}void *reallocate(void *p,size_t n)override{return realloc(p,n);}};
ArduinoJson::Allocator *psramJsonAllocator(){static Allocator a;return &a;}
uint32_t outEndpointFloodSeconds(){return 5;}uint32_t inEndpointFloodSeconds(){return 1;}
bool getCurrentUnixTime(uint32_t &value){value=1800000000+tick/1000;return true;}
bool otaActivationPending(){return ota;}bool otaTrialPending(){return false;}
EndpointBackendResult executeRemoteHttpRequest(const String&,const String &url,const String &settings,bool,uint32_t,const char*,const double*,const String &arguments,const String&){requests.push_back({tick,url.c_str(),arguments.c_str(),settings.c_str()});if(disconnectDuringRequest){auto *manager=disconnectDuringRequest;disconnectDuringRequest=nullptr;manager->invalidateTransportConnection("ble","peer");}EndpointBackendResult result;result.statusCode=httpCode;result.responseBody=httpBody;result.requestStarted=true;return result;}
EndpointBackendResult executeBleRequest(JsonObjectConst endpoint,const String &settings,bool valid,uint32_t now,const String &arguments,const String &schema){return executeRemoteHttpRequest("ble-json",endpoint["ble"]["path"]|"",settings,valid,now,nullptr,nullptr,arguments,schema);}
bool beginBle(){return true;}void serviceBle(){}
const char *bleOperation(const String &,JsonObjectConst,JsonObject){return nullptr;}
}
int main(){using namespace prakiva;
    ResourceRegistry registry;
    assert(!deserializeJson(registry.data,R"([
        {"id":"incoming","type":"endpoint","origin":"user","contract_version":2,"direction":"in","protocol":"http-post","path":"/reading","secret_key":"test-secret","returns":{"value":"float","ready":"bool"},"stale_after_seconds":5},
        {"id":"poll","contract_version":2,"direction":"out","protocol":"http-get","endpoint_uri":"http://poll","poll_interval_seconds":2,"returns":{"value":"float","ready":"bool"}},
        {"id":"command","contract_version":2,"direction":"out","protocol":"http-post","endpoint_uri":"http://command","arguments":{"speed":"int"},"command_field":"speed","returns":{"value":"float","ready":"bool"},"flood_control_seconds":10},
        {"id":"action","type":"endpoint","origin":"user","contract_version":2,"direction":"in","protocol":"http-post","path":"/action","secret_key":"test-secret","response":{"message":"received"}},
        {"id":"signal","contract_version":2,"direction":"out","protocol":"http-post","endpoint_uri":"http://signal","arguments":{"enabled":"bool"}}
    ])"));
    ResourceManager manager;hostAllocationFail=true;
    assert(!manager.begin(registry)&&!manager.ready()&&tasks.empty());
    hostAllocationFail=false;assert(manager.begin(registry));assert(tasks.size()==3&&requests.empty());
    JsonDocument response;uint32_t retry=0,timestamp=0;double number=99;
    JsonDocument scriptStatus,scriptValues;
    assert(!manager.copyValues("incoming",scriptValues,nullptr,scriptStatus.to<JsonObject>()));
    assert(scriptStatus["received"]==false&&scriptStatus["valid"]==false&&scriptStatus["busy"]==false);
    assert(scriptStatus.size()==5&&requests.empty());
    JsonDocument frozenStatus;frozenStatus.set(scriptStatus);
    assert(manager.receive("/missing","http-post","test-secret","{}",response,retry)==404);
    assert(manager.receive("/reading","http-get","test-secret","{}",response,retry)==405);
    assert(manager.receive("/reading","http-post","bad","{}",response,retry)==401);
    assert(!manager.readNumeric("incoming","value",number,timestamp));
    tick=100;assert(manager.receive("/reading","http-post","test-secret","{\"value\":0,\"ready\":false}",response,retry)==429&&retry==900);
    tick=1000;assert(manager.receive("/reading","http-post","test-secret","{\"value\":0,\"ready\":false}",response,retry)==200);
    assert(response["accepted"]==true&&response["sample_sequence"]==1&&!response["secret_key"].is<const char*>());
    for(int i=0;i<1000;++i){assert(manager.readNumeric("incoming","value",number,timestamp)&&number==0);assert(manager.readNumeric("incoming","ready",number,timestamp)&&number==0);}
    assert(requests.empty());
    assert(manager.copyValues("incoming",scriptValues,nullptr,scriptStatus.to<JsonObject>()));
    assert(scriptStatus["received"]==true&&scriptStatus["valid"]==true&&scriptValues["value"]==0&&scriptValues["ready"]==false);
    assert(frozenStatus["received"]==false); // Snapshot owns its captured status.
    tick=2000;assert(manager.receive("/reading","http-post","test-secret","{\"value\":9}",response,retry)==400);
    assert(manager.readNumeric("incoming","value",number,timestamp)&&number==0);
    tick=3000;assert(manager.receive("/reading","http-post","test-secret","{\"value\":9,\"ready\":0}",response,retry)==400);
    tick=4000;assert(manager.receive("/reading","http-post","test-secret",String(std::string(4097,'x')),response,retry)==413);
    tick=6000;assert(!manager.readNumeric("incoming","value",number,timestamp));
    scriptValues.clear();assert(!manager.copyValues("incoming",scriptValues,nullptr,scriptStatus.to<JsonObject>()));
    assert(scriptStatus["received"]==true&&scriptStatus["valid"]==false&&scriptStatus["state"]=="STALE"&&scriptValues.isNull());
    JsonDocument status;assert(manager.appendStatus("incoming",status.to<JsonObject>()));assert(status["valid"]==false&&status["state"]=="STALE"&&status["values"]["value"]==0);
    tick=7000;assert(manager.receive("/action","http-post","test-secret","{}",response,retry)==200&&response["message"]=="received");assert(!manager.readNumeric("action","value",number,timestamp));
    tick=8000;ota=true;assert(manager.receive("/reading","http-post","test-secret","{\"value\":1,\"ready\":true}",response,retry)==503);ota=false;
    tick=9000;assert(manager.receive("/reading","http-post","test-secret","{\"value\":1,\"ready\":true}",response,retry)==200);
    assert(manager.readNumeric("incoming","value",number,timestamp)&&number==1);
    // The real worker code is stepped once at a time with fake clock/network/RTOS primitives.
    tick=10000;manager.acquisitionCycle();runOne(0);assert(requests.size()==1&&manager.readNumeric("poll","value",number,timestamp)&&number==12.5);
    tick=12000;runOne(0);assert(!manager.outBusy()); // Acquisition queues must not permanently block OTA.
    JsonDocument arg;arg["speed"]=10;uint32_t sequence=0;
    assert(manager.submitCommand("incoming",JsonVariantConst(),sequence,arg.as<JsonObjectConst>()));
    assert(!manager.submitCommand("command",JsonVariantConst(),sequence,arg.as<JsonObjectConst>()));
    assert(manager.outBusy()); // Explicit actions still retain the OTA interlock.
    assert(!manager.copyValues("command",scriptValues,nullptr,scriptStatus.to<JsonObject>()));
    assert(scriptStatus["busy"]==true&&scriptStatus["received"]==false);
    assert(manager.submitCommand("command",JsonVariantConst(),sequence,arg.as<JsonObjectConst>()));
    tick=13000;runOne(1);assert(requests.size()==1); // Shared global cooldown.
    tick=15000;runOne(1);assert(requests.size()==2);bool success=false;assert(manager.commandCompleted("command",sequence,success)&&success);
    assert(manager.readNumeric("command","value",number,timestamp)&&number==12.5); // OUT responses are sources too.
    tick=16000;assert(!manager.submitCommand("command",JsonVariantConst(),sequence,arg.as<JsonObjectConst>()));runOne(1);assert(requests.size()==2);
    assert(manager.copyValues("command",scriptValues,nullptr,scriptStatus.to<JsonObject>()));
    assert(scriptStatus["valid"]==true&&scriptStatus["busy"]==true&&scriptStatus["received"]==true); // Busy does not discard fresh data.
    tick=20000;manager.acquisitionCycle();runOne(0);assert(requests.size()==3);runOne(1);assert(requests.size()==3);
    tick=25000;runOne(1);assert(requests.size()==4&&manager.commandCompleted("command",sequence,success)&&success);
    for(int i=0;i<1000;++i){JsonDocument sample;assert(manager.copyValues("poll",sample));}assert(requests.size()==4);
    tick=30000;manager.acquisitionCycle();httpBody="{\"value\":7}";runOne(0);assert(!manager.readNumeric("poll","value",number,timestamp)); // No partial publication.
    JsonDocument previous;manager.appendStatus("poll",previous.to<JsonObject>());assert(previous["values"]["value"]==12.5&&previous["valid"]==false);
    assert(!manager.copyValues("poll",scriptValues,nullptr,scriptStatus.to<JsonObject>()));
    assert(scriptStatus["received"]==true&&scriptStatus["valid"]==false&&scriptStatus["busy"]==false);
    JsonDocument proposed;
    proposed["user_resources"]["incoming"].set(registry.at(0));for(const char *key:{"id","type","origin"})proposed["user_resources"]["incoming"].remove(key);
    proposed["user_resources"]["action"].set(registry.at(3));for(const char *key:{"id","type","origin"})proposed["user_resources"]["action"].remove(key);
    manager.retireIncoming(proposed.as<JsonObjectConst>());
    tick=31000;assert(manager.receive("/reading","http-post","test-secret","{\"value\":5,\"ready\":false}",response,retry)==200);
    JsonDocument beforePolicy,afterPolicy;assert(manager.appendStatus("incoming",beforePolicy.to<JsonObject>()));
    proposed["app_configuration"]["controls"]["heater"]["inlineConfigurations"]["output"]["manualOn"]=true;
    manager.retireIncoming(proposed.as<JsonObjectConst>());
    assert(manager.appendStatus("incoming",afterPolicy.to<JsonObject>()));
    assert(afterPolicy["state"]=="AVAILABLE"&&afterPolicy["valid"]==true&&afterPolicy["sample_sequence"]==beforePolicy["sample_sequence"]);
    assert(manager.admitIncoming("/action",retry)==429&&retry==1000); // Shared cooldown still applies; the route is not retired (410).
    puts("Policy-only Apply passed with production registry metadata: IN routes and their valid cache/sequence remain unchanged.");
    proposed["user_resources"].remove("incoming");manager.retireIncoming(proposed.as<JsonObjectConst>());
    assert(!manager.readNumeric("incoming","value",number,timestamp));
    assert(!manager.copyValues("incoming",scriptValues,nullptr,scriptStatus.to<JsonObject>()));
    assert(scriptStatus["received"]==true&&scriptStatus["valid"]==false&&scriptStatus["state"]=="RETIRED");
    tick=32000;assert(manager.receive("/reading","http-post","test-secret","{\"value\":5,\"ready\":false}",response,retry)==410);
    JsonDocument signal;signal["enabled"]=false;tick=33000;assert(!manager.submitCommand("signal",JsonVariantConst(),sequence,signal.as<JsonObjectConst>()));
    tick=35000;httpCode=204;httpBody="";runOne(2);assert(requests.size()==6&&manager.commandCompleted("signal",sequence,success)&&success);
    JsonDocument noData;assert(!manager.copyValues("signal",noData));
    assert(!manager.copyValues("signal",noData,nullptr,scriptStatus.to<JsonObject>()));
    assert(scriptStatus["received"]==false&&scriptStatus["valid"]==false&&scriptStatus["busy"]==false);
    assert(!manager.copyValues("missing",noData,nullptr,scriptStatus.to<JsonObject>()));
    assert(scriptStatus["state"]=="UNAVAILABLE"&&scriptStatus["valid"]==false);
    // Accepted action-only calls have event identity without claiming business data.
    tick=40000;assert(manager.receive("/action","http-post","test-secret","{}",response,retry)==200);
    JsonDocument actionStatus;assert(!manager.copyValues("action",noData,nullptr,actionStatus.to<JsonObject>()));assert(actionStatus["sequence"]==2&&actionStatus["received"]==false);
    tick=42000;assert(manager.receive("/action","http-post","wrong","{}",response,retry)==401);
    assert(!manager.copyValues("action",noData,nullptr,actionStatus.as<JsonObject>()));assert(actionStatus["sequence"]==2);
    assert(endpointCooldownRemaining(true,20,0xfffffff0U,100)==64); // millis() rollover.
    assert(endpointSecretMatches("abc","abc")&&!endpointSecretMatches("abc","ab")&&!endpointSecretMatches("",""));

    assert(manager.pauseForDebug());
    const auto beforeDebug=requests.size();
    assert(manager.admitIncoming("/action",retry)==423);
    assert(manager.receive("/action","http-post","test-secret","{}",response,retry)==423&&response["error"]=="DEBUG_ACTIVE");
    assert(!manager.copyValues("action",noData,nullptr,actionStatus.as<JsonObject>())&&actionStatus["sequence"]==2);
    manager.acquisitionCycle();runOne(0);assert(requests.size()==beforeDebug);
    assert(!strcmp(manager.submitCommand("signal",JsonVariantConst(),sequence,signal.as<JsonObjectConst>()),"DEBUG_ACTIVE"));
    tick=50000;manager.beginDebugAcquisition();assert(!manager.finishDebugAcquisition());
    manager.cancelDebugAcquisition();assert(manager.finishDebugAcquisition());runOne(0);assert(requests.size()==beforeDebug);
    tick=60000;manager.beginDebugAcquisition();runOne(0);assert(manager.finishDebugAcquisition()&&requests.size()==beforeDebug+1);
    manager.resumeAfterDebug();tick=62000;assert(manager.receive("/action","http-post","test-secret","{}",response,retry)==200);
    assert(!manager.submitCommand("signal",JsonVariantConst(),sequence,signal.as<JsonObjectConst>()));assert(!manager.pauseForDebug());runOne(2);
    tick=70000;runOne(2);assert(manager.pauseForDebug());
    JsonDocument frozenRequest;frozenRequest["additional_json"]["speed"]=42;frozenRequest["sensor_mappings"].to<JsonArray>();frozenRequest["include_controller_time"]=false;
    assert(!manager.submitDebugRequest("command",frozenRequest.as<JsonObjectConst>()));assert(!manager.finishDebugAcquisition());
    httpCode=200;httpBody="{\"value\":12.5,\"ready\":false}";tick=75000;runOne(1);assert(manager.finishDebugAcquisition());
    JsonDocument capturedRequest;assert(!deserializeJson(capturedRequest,requests.back().settings));assert(capturedRequest["additional_json"]["speed"]==42&&capturedRequest["sensor_mappings"].size()==0);
    assert(manager.receive("/action","http-post","test-secret","{}",response,retry)==423);
    manager.resumeAfterDebug();assert(!manager.submitCommand("command",JsonVariantConst(),sequence,arg.as<JsonObjectConst>()));tick=90000;runOne(1);assert(requests.back().settings!=""&&requests.back().args.find("10")!=std::string::npos); // Normal requests do not reuse debug settings.
    ResourceRegistry bleRegistry;assert(!deserializeJson(bleRegistry.data,R"([{"id":"ble_in","contract_version":2,"direction":"in","protocol":"ble-json","path":"/ble_in","secret_key":"ble-secret","returns":{"value":"float","ready":"bool"},"stale_after_seconds":5}])"));
    ResourceManager bleManager;assert(bleManager.begin(bleRegistry));
    tick=100000;assert(bleManager.receive("/ble_in","http-post","ble-secret","{}",response,retry)==405);
    assert(bleManager.receive("/ble_in","ble-json","bad","{}",response,retry)==401);
    tick+=1000;assert(bleManager.receive("/ble_in","ble-json","ble-secret",R"({"value":0,"ready":false})",response,retry)==200);
    assert(bleManager.readNumeric("ble_in","value",number,timestamp)&&number==0);
    assert(bleManager.pauseForDebug());tick+=1000;
    assert(bleManager.receive("/ble_in","ble-json","ble-secret",R"({"value":10,"ready":true})",response,retry)==423);
    assert(bleManager.readNumeric("ble_in","value",number,timestamp)&&number==0);
    bleManager.resumeAfterDebug();ota=true;assert(bleManager.receive("/ble_in","ble-json","ble-secret",R"({"value":10,"ready":true})",response,retry)==503);ota=false;
    tick+=5000;assert(!bleManager.readNumeric("ble_in","value",number,timestamp));
    ResourceRegistry recoveryRegistry;assert(!deserializeJson(recoveryRegistry.data,R"([
      {"id":"led","direction":"out","protocol":"ble-json","ble":{"connection_id":"peer"},"arguments":{"value":"float"},"command_field":"value","returns":{"value":"float"}},
      {"id":"temperature","direction":"out","protocol":"ble-json","ble":{"connection_id":"peer"},"returns":{"value":"float"}},
      {"id":"unrelated","direction":"out","protocol":"http-get","endpoint_uri":"http://other","returns":{"value":"float"}}
    ])"));
    const size_t recoveryBase=tasks.size();ResourceManager recovery;assert(recovery.begin(recoveryRegistry));JsonDocument level;level.set(1.0);uint32_t ledSequence=0,otherSequence=0;
    httpBody=R"({"value":1})";tick=120000;
    assert(!recovery.submitCommand("led",level.as<JsonVariantConst>(),ledSequence));runOne(recoveryBase);
    assert(recovery.commandCompleted("led",ledSequence,success)&&success&&recovery.readNumeric("led","value",number,timestamp));
    tick+=5000;assert(!recovery.submitCommand("unrelated",JsonVariantConst(),otherSequence));runOne(recoveryBase+2);
    assert(recovery.commandCompleted("unrelated",otherSequence,success)&&success);
    recovery.invalidateTransportConnection("ble","other_peer");assert(recovery.commandCompleted("led",ledSequence,success)&&success);
    recovery.invalidateTransportConnection("ble","peer");assert(recovery.commandCompleted("led",ledSequence,success)&&!success);assert(!recovery.readNumeric("led","value",number,timestamp));
    assert(recovery.commandCompleted("unrelated",otherSequence,success)&&success);
    // Queued work from the disconnected peer must finish as rejected, not replay later.
    assert(!recovery.submitCommand("led",level.as<JsonVariantConst>(),ledSequence));const auto beforeCancelled=requests.size();
    recovery.invalidateTransportConnection("ble","peer");runOne(recoveryBase);assert(requests.size()==beforeCancelled);assert(recovery.commandCompleted("led",ledSequence,success)&&!success);
    // Even a successful response from an older generation cannot restore validity.
    tick+=5000;assert(!recovery.submitCommand("led",level.as<JsonVariantConst>(),ledSequence));disconnectDuringRequest=&recovery;runOne(recoveryBase);
    assert(recovery.commandCompleted("led",ledSequence,success)&&!success);assert(!recovery.readNumeric("led","value",number,timestamp));
    tick+=5000;assert(!recovery.submitCommand("led",level.as<JsonVariantConst>(),ledSequence));runOne(recoveryBase);assert(recovery.commandCompleted("led",ledSequence,success)&&success);
    puts("BLE disconnect recovery passed: scoped acknowledgement/cache invalidation, queued cancellation, old-generation rejection and new-generation recovery.");
    puts("BLE incoming caches passed: protocol separation, key checks, false/zero, debug freeze, OTA admission and freshness.");
    puts("Endpoint debug pause passed: no IN cache/event mutations, no unsolicited OUT work, explicit paced acquisition, queued cancellation, idle admission and resume.");
    puts("Production endpoint runtime passed: authentication, atomic caches, false/zero, freshness, body limits, OTA admission, action-only endpoints, cache-only reads, both-direction sources, one outstanding invocation, required arguments, global/per-endpoint cooldowns and actual worker scheduling.");
}
