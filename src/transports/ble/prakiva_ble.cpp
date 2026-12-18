#include "core/prakiva_build_features.h"
#if PRAKIVA_BLE_ENABLED
#include "core/prakiva_ble.h"
#include "core/prakiva_log.h"
#include <esp_memory_utils.h>
#include <nimble/esp_port/port/include/esp_nimble_mem.h>
#include "core/prakiva_psram_allocator.h"
#include "core/prakiva_psram_object.h"
#include "core/prakiva_storage.h"
#include "core/prakiva_json.h"
#include "core/prakiva_debug.h"
#include "core/prakiva_ota.h"
#include "core/prakiva_reboot.h"
#include "product/prakiva_ble_contract.h"
#include "product/prakiva_resource_manager.h"
#include <NimBLEDevice.h>
#include <cstring>
#include <atomic>
#include "core/prakiva_device.h"
#include "core/prakiva_identity.h"

#ifndef PRAKIVA_BLE_HOST_PSRAM
#error "BLE memory policy missing: configure_ble_memory.py must run before compilation"
#endif

namespace prakiva {
namespace {
// Radio/GATT work runs off the owner loop. The host callbacks only copy bounded frames.
struct Inbox { uint16_t handle=0xffff; uint32_t ticket=0; bool pending=false; char request[BLE_MESSAGE_LIMIT+1]={}; char response[BLE_MESSAGE_LIMIT+1]={}; };
struct Peer { NimBLEClient *client=nullptr; String id; uint32_t nextAttempt=0; };
struct State {
    JsonDocument configuration{psramJsonAllocator()},status{psramJsonAllocator()},job{psramJsonAllocator()};
    SemaphoreHandle_t lock=nullptr,radio=nullptr;
    TaskHandle_t task=nullptr;
    Inbox incoming[3]; Peer peers[BLE_CONNECTION_LIMIT];
    std::atomic<bool> initialized{false};bool ready=false,jobPending=false; uint32_t serial=0,jobId=0,incomingSerial=0;
    NimBLECharacteristic *response=nullptr;
};
PsramObject<State> state;
// Callback notification uses internal RAM; bulk peer/cache state remains in PSRAM.
std::atomic<uint32_t> disconnectedPeers{0};
bool locked(){return state&&xSemaphoreTake(state->lock,0)==pdTRUE;}
bool blocked(){return otaActivationPending()||otaTrialPending();}
class Mailbox final:public NimBLECharacteristicCallbacks {
    void onWrite(NimBLECharacteristic *characteristic,NimBLEConnInfo &info) override {
        if(!info.isEncrypted()||!locked())return;
        const auto value=characteristic->getValue();
        if(value.size()&&value.size()<=BLE_MESSAGE_LIMIT){
            Inbox *slot=nullptr;
            for(auto &entry:state->incoming)if(entry.handle==info.getConnHandle()){slot=&entry;break;}
            if(!slot)for(auto &entry:state->incoming)if(entry.handle==0xffff){entry.handle=info.getConnHandle();slot=&entry;break;}
            // A second write cannot replace an in-flight accepted request.
            if(slot&&!slot->pending){memcpy(slot->request,value.data(),value.size());slot->request[value.size()]=0;slot->ticket=++state->incomingSerial;slot->pending=true;slot->response[0]=0;}
        }
        xSemaphoreGive(state->lock);
    }
    void onRead(NimBLECharacteristic *characteristic,NimBLEConnInfo &info) override {
        if(!info.isEncrypted()||!locked()){characteristic->setValue("{}");return;}
        const char *response="{}";
        for(auto &entry:state->incoming)if(entry.handle==info.getConnHandle()){response=*entry.response?entry.response:"{}";break;}
        characteristic->setValue(response);xSemaphoreGive(state->lock);
    }
} mailbox;
class ServerCallbacks final:public NimBLEServerCallbacks {
    void onDisconnect(NimBLEServer*,NimBLEConnInfo &info,int) override {
        if(state&&xSemaphoreTake(state->lock,portMAX_DELAY)==pdTRUE){for(auto &entry:state->incoming)if(entry.handle==info.getConnHandle())entry=Inbox();xSemaphoreGive(state->lock);}
        NimBLEDevice::startAdvertising();
    }
} serverCallbacks;
class PeerCallbacks final:public NimBLEClientCallbacks {
    void onDisconnect(NimBLEClient *client,int) override {
        // Only a bounded notification crosses from the BLE host to the owner loop.
        if(state)for(size_t i=0;i<BLE_CONNECTION_LIMIT;++i)if(state->peers[i].client==client){disconnectedPeers.fetch_or(uint32_t(1)<<i);break;}
    }
} peerCallbacks;
bool initializeRadio(){
    if(state->initialized)return true;
    // Check the real linked allocator before starting the radio. No internal
    // fallback is allowed when this profile requests PSRAM host allocations.
    void *probe=nimble_platform_mem_malloc(sizeof(uint32_t));
    if(!probe){PRAKIVA_LOGE("BLE", "Host allocator probe failed; BLE remains unavailable");return false;}
    const bool external=esp_ptr_external_ram(probe);
    nimble_platform_mem_free(probe);
#if PRAKIVA_BLE_HOST_PSRAM
    if(!external){PRAKIVA_LOGE("BLE", "Host allocator is internal despite PSRAM profile; inspect build configuration");return false;}
#endif
    if(!isIdentityReady())return false;
    const std::string radioName=std::string("Prakiva-")+std::string(getDeviceId(),8);
    if(!NimBLEDevice::init(radioName))return false;
    PRAKIVA_LOGI("BLE", "Host allocator=%s; controller/NPL and task stacks remain internal",external?"PSRAM":"internal");
    NimBLEDevice::setMTU(517);
    // LE Secure Connections with encrypted attributes plus an endpoint-specific key.
    // Just Works has no MITM protection: commission only in a trusted environment.
    NimBLEDevice::setSecurityAuth(true,false,true);
    NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);
    bool incoming=false;
    for(JsonPairConst e:state->configuration["user_resources"].as<JsonObjectConst>())if(!strcmp(e.value()["protocol"]|"","ble-json")&&!strcmp(e.value()["direction"]|"","in"))incoming=true;
    if(incoming){
        auto *server=NimBLEDevice::createServer();if(!server)return false;
        server->setCallbacks(&serverCallbacks,false);
        auto *service=server->createService(BLE_ENDPOINT_SERVICE);if(!service)return false;
        auto *request=service->createCharacteristic(BLE_ENDPOINT_REQUEST,NIMBLE_PROPERTY::WRITE|NIMBLE_PROPERTY::WRITE_ENC,BLE_MESSAGE_LIMIT);
        state->response=service->createCharacteristic(BLE_ENDPOINT_RESPONSE,NIMBLE_PROPERTY::READ|NIMBLE_PROPERTY::READ_ENC,BLE_MESSAGE_LIMIT);
        if(!request||!state->response)return false;
        request->setCallbacks(&mailbox);state->response->setCallbacks(&mailbox);
        service->start();auto *advertising=NimBLEDevice::getAdvertising();
        // Keep the 128-bit service in the primary packet and the complete name
        // in the separate scan response: both must fit legacy 31-byte packets.
        NimBLEAdvertisementData advertisement,scanResponse;
        if(!advertisement.setFlags(BLE_HS_ADV_F_DISC_GEN|BLE_HS_ADV_F_BREDR_UNSUP)||
           !advertisement.addServiceUUID(BLE_ENDPOINT_SERVICE)||!scanResponse.setName(radioName)||
           !advertising->setAdvertisementData(advertisement)||!advertising->setScanResponseData(scanResponse))return false;
        advertising->enableScanResponse(true);
        if(!advertising->start())return false;
        PRAKIVA_LOGI("BLE", "Advertising as %s",radioName.c_str());
    }
    state->initialized=true;return true;
}
bool connectPeer(Peer &peer,JsonObjectConst settings,String *error=nullptr){
    const auto fail=[&](const char *reason){
        if(error){*error=reason;if(peer.client)*error+=String(" (BLE error ")+String(peer.client->getLastError())+")";}
        return false;
    };
    if(!initializeRadio())return fail("BLE initialization failed");
    const NimBLEAddress address(std::string(settings["address"]|""),settings["address_type"]|uint8_t(0));
    if(peer.client&&peer.client->getPeerAddress()!=address){NimBLEDevice::deleteClient(peer.client);peer.client=nullptr;}
    if(!peer.client){peer.client=NimBLEDevice::createClient();if(!peer.client)return fail("No BLE client slot available");peer.client->setConnectTimeout(3000);if(!peer.id.isEmpty())peer.client->setClientCallbacks(&peerCallbacks,false);}
    if(!peer.client->isConnected()&&!peer.client->connect(address))return fail("Could not connect to the selected BLE address; check that the peer is advertising");
    if(!peer.client->getConnInfo().isEncrypted()&&!peer.client->secureConnection()){fail("BLE encryption failed");peer.client->disconnect();return false;}
    auto *service=peer.client->getService(BLE_ENDPOINT_SERVICE);
    auto *request=service?service->getCharacteristic(BLE_ENDPOINT_REQUEST):nullptr;
    auto *response=service?service->getCharacteristic(BLE_ENDPOINT_RESPONSE):nullptr;
    if(!request||!request->canWrite()||!response||!response->canRead()){fail("Prakiva BLE endpoint service or required characteristics are unavailable; apply IN endpoints and reboot the peer");peer.client->disconnect();return false;}
    return true;
}
Peer *findPeer(const char *id){for(auto &peer:state->peers)if(peer.id==id)return &peer;return nullptr;}
void publishPeers(){
    if(!locked())return;
    // The boot-owned peer catalogue is fixed. Update fields in place instead of
    // discarding and rebuilding the entire status tree on every worker turn.
    auto connections=state->status["connections"].as<JsonObject>();
    if(connections.isNull())connections=state->status["connections"].to<JsonObject>();
    for(auto &peer:state->peers)if(!peer.id.isEmpty()){
        connections[peer.id]["connected"]=peer.client&&peer.client->isConnected();
        connections[peer.id]["state"]=peer.client&&peer.client->isConnected()?"CONNECTED":"DISCONNECTED";
    }
    xSemaphoreGive(state->lock);
}
void task(void*){
    xSemaphoreTake(state->radio,portMAX_DELAY);initializeRadio();xSemaphoreGive(state->radio);
    for(;;){
        JsonDocument job{psramJsonAllocator()};bool pending=false;
        if(locked()){pending=state->jobPending;if(pending){job.set(state->job);state->jobPending=false;}xSemaphoreGive(state->lock);}
        if(pending&&xSemaphoreTake(state->radio,pdMS_TO_TICKS(10000))==pdTRUE){
            JsonDocument result{psramJsonAllocator()};result["job_id"]=job["job_id"];result["kind"]=job["kind"];result["done"]=true;result["success"]=false;
            if(!blocked()&&!debugActive()&&initializeRadio()){
                if(job["kind"]=="scan"){
                    auto *scan=NimBLEDevice::getScan();scan->setActiveScan(true);scan->setMaxResults(20);
                    const auto found=scan->getResults(4000);auto devices=result["devices"].to<JsonArray>();
                    for(int i=0;i<found.getCount();++i){auto *device=found.getDevice(i);auto item=devices.add<JsonObject>();
                        item["address"]=device->getAddress().toString();item["address_type"]=device->getAddress().getType();item["name"]=device->getName();item["rssi"]=device->getRSSI();item["compatible"]=device->isAdvertisingService(NimBLEUUID(BLE_ENDPOINT_SERVICE));}
                    scan->clearResults();result["success"]=true;
                }else{
                    // NimBLE rejects a second client connection to the same address.
                    // Reuse a connected saved peer under the radio lock; a test must
                    // never delete that client or replace its saved configuration.
                    const NimBLEAddress address(std::string(job["connection"]["address"]|""),job["connection"]["address_type"]|uint8_t(0));
                    Peer *connected=nullptr;
                    for(auto &peer:state->peers)
                        if(peer.client&&peer.client->isConnected()&&peer.client->getPeerAddress()==address){connected=&peer;break;}
                    Peer candidate;
                    String testError;
                    result["success"]=connectPeer(connected?*connected:candidate,job["connection"],&testError);
                    if(!result["success"].as<bool>())result["error"]=testError;
                    if(!connected&&candidate.client)NimBLEDevice::deleteClient(candidate.client);
                }
            }else result["error"]="BLE unavailable during debug or OTA";
            xSemaphoreGive(state->radio);
            xSemaphoreTake(state->lock,portMAX_DELAY);state->status["job"].set(result);xSemaphoreGive(state->lock);
        }else if(pending){
            xSemaphoreTake(state->lock,portMAX_DELAY);state->status["job"]["done"]=true;state->status["job"]["success"]=false;state->status["job"]["error"]="BLE radio busy; retry later";xSemaphoreGive(state->lock);
        }
        // Reconnect saved peers with bounded backoff, without blocking the main loop.
        if(!blocked()&&!debugActive()&&xSemaphoreTake(state->radio,0)==pdTRUE){
            for(auto &peer:state->peers)if(!peer.id.isEmpty()&&(!peer.client||!peer.client->isConnected())&&int32_t(millis()-peer.nextAttempt)>=0){
                connectPeer(peer,state->configuration["ble_connections"][peer.id]);peer.nextAttempt=millis()+15000;
                break;
            }
            publishPeers();xSemaphoreGive(state->radio);
        }
        vTaskDelay(pdMS_TO_TICKS(200));
    }
}
bool ensureTask(){
    if(!state)return false;
    if(state->task)return true;
    return xTaskCreatePinnedToCore(task,"ble_transport",8192,nullptr,1,&state->task,0)==pdPASS;
}
}
bool beginBle(){
    if(state)return state->ready;
    state=makePsramObject<State>();if(!state)return false;
    state->lock=xSemaphoreCreateMutex();state->radio=xSemaphoreCreateMutex();if(!state->lock||!state->radio)return false;
    String json,error,message;uint32_t timestamp=0;
    if(!loadConfigurationJson(json,timestamp,error,message)){if(error!="CONFIGURATION_NOT_FOUND")return false;json="{}";}
    if(parseConfigurationJson(state->configuration,json))return false;
    std::string validationError;if(!validateBleConfiguration(state->configuration.as<JsonObjectConst>(),validationError))return false;
    // Keep only the boot-owned transport configuration, not a second full model copy.
    JsonDocument retained{psramJsonAllocator()};
    retained["ble_connections"].set(state->configuration["ble_connections"]);
    for(JsonPairConst pair:state->configuration["user_resources"].as<JsonObjectConst>())if(!strcmp(pair.value()["protocol"]|"","ble-json")&&!strcmp(pair.value()["direction"]|"","in"))retained["user_resources"][pair.key()].set(pair.value());
    if(retained.overflowed())return false;
    state->configuration=std::move(retained);
    size_t index=0;for(JsonPairConst pair:state->configuration["ble_connections"].as<JsonObjectConst>())if(index<BLE_CONNECTION_LIMIT)state->peers[index++].id=pair.key().c_str();
    state->status["contract_version"]=1;state->status["connections"].to<JsonObject>();
    bool needed=index>0;
    for(JsonPairConst pair:state->configuration["user_resources"].as<JsonObjectConst>())if(!strcmp(pair.value()["protocol"]|"","ble-json"))needed=true;
    if(needed){if(!ensureTask())return false;}
    state->ready=true;return true;
}
void serviceBle(){
    if(!state||!state->task)return;
    const uint32_t lost=disconnectedPeers.exchange(0);
    for(size_t i=0;i<BLE_CONNECTION_LIMIT;++i)if(lost&(uint32_t(1)<<i))resourceManager.invalidateTransportConnection("ble",state->peers[i].id.c_str());
    // Service one bounded incoming frame per loop. All cache mutations stay on this thread.
    char input[BLE_MESSAGE_LIMIT+1];int selected=-1;uint16_t handle=0xffff;uint32_t ticket=0;
    if(!locked())return;
    for(int i=0;i<3;++i)if(state->incoming[i].pending){selected=i;handle=state->incoming[i].handle;ticket=state->incoming[i].ticket;strcpy(input,state->incoming[i].request);break;}
    xSemaphoreGive(state->lock);if(selected<0)return;
    JsonDocument request{psramJsonAllocator()},reply{psramJsonAllocator()},body{psramJsonAllocator()};
    int code=400;uint32_t retry=0;
    if(!deserializeJson(request,input,DeserializationOption::NestingLimit(5))&&request["v"]==1&&request["id"].is<uint32_t>()&&request["path"].is<const char *>()&&request["key"].is<const char *>()&&request["data"].is<JsonObject>()){
        String payload;serializeJson(request["data"],payload);
        code=resourceManager.receive(request["path"],"ble-json",request["key"],payload,body,retry);
        reply["id"]=request["id"];
    }else body["error"]="INVALID_BLE_MESSAGE";
    reply["v"]=1;reply["code"]=code;reply["data"].set(body);if(retry)reply["retry_after_ms"]=retry;
    if(measureJson(reply)>BLE_MESSAGE_LIMIT||reply.overflowed()){reply["data"].to<JsonObject>()["error"]="BLE_RESPONSE_TOO_LARGE";reply["code"]=413;}
    xSemaphoreTake(state->lock,portMAX_DELAY);
    auto &slot=state->incoming[selected];
    if(slot.handle==handle&&slot.ticket==ticket){serializeJson(reply,slot.response,sizeof(slot.response));slot.pending=false;}
    xSemaphoreGive(state->lock);
}
const char *bleOperation(const String &operation,JsonObjectConst request,JsonObject response){
    if(!state||!state->ready)return "BLE_UNAVAILABLE";
    if(operation!="get_ble_status"&&(debugActive()||otaInterlockPhase()!=OtaInterlockPhase::Normal||controllerRebootPending()))return "BLE_OPERATION_BLOCKED";
    if(operation!="get_ble_status"&&!ensureTask())return "BLE_UNAVAILABLE";
    if(!locked())return "BLE_BUSY";
    if(operation=="get_ble_status"){
        response.set(state->status.as<JsonObjectConst>());response["enabled"]=true;response["initialized"]=state->initialized.load();
        xSemaphoreGive(state->lock);return nullptr;
    }
    if(debugActive()||blocked()){xSemaphoreGive(state->lock);return "BLE_OPERATION_BLOCKED";}
    if(state->jobPending||state->status["job"]["done"]==false){xSemaphoreGive(state->lock);return "BLE_BUSY";}
    if(operation=="test_ble_connection"){
        JsonDocument check{psramJsonAllocator()};check["ble_connections"]["candidate"].set(request["connection"]);
        std::string error;if(!validateBleConfiguration(check.as<JsonObjectConst>(),error)){xSemaphoreGive(state->lock);return "INVALID_BLE_CONNECTION";}
    }
    state->job.clear();state->job["kind"]=operation=="start_ble_scan"?"scan":"test";state->job["job_id"]=++state->jobId;
    if(operation=="test_ble_connection")state->job["connection"].set(request["connection"]);
    if(state->job.overflowed()){xSemaphoreGive(state->lock);return "OUT_OF_MEMORY";}
    state->status["job"].set(state->job);state->status["job"].remove("connection");state->status["job"]["done"]=false;
    state->jobPending=true;response["job_id"]=state->jobId;xSemaphoreGive(state->lock);return nullptr;
}
EndpointBackendResult executeBleRequest(JsonObjectConst endpoint,const String &requestConfig,bool timeValid,uint32_t unixTime,const String &arguments,const String &schema){
    EndpointBackendResult result;
    if(!state||blocked()||xSemaphoreTake(state->radio,pdMS_TO_TICKS(8000))!=pdTRUE)return result;
    const auto finish=[&](){publishPeers();xSemaphoreGive(state->radio);return result;};
    Peer *peer=findPeer(endpoint["ble"]["connection_id"]|"");
    if(!peer||!connectPeer(*peer,state->configuration["ble_connections"][peer->id]))return finish();
    JsonDocument payload{psramJsonAllocator()},request{psramJsonAllocator()};
    if(!buildEndpointPayload(requestConfig,timeValid,unixTime,nullptr,nullptr,arguments,schema,payload,result))return finish();
    const uint32_t id=++state->serial;
    request["v"]=1;request["id"]=id;request["path"]=endpoint["ble"]["path"];request["key"]=endpoint["ble"]["secret_key"];request["data"].set(payload);
    if(request.overflowed()||measureJson(request)>BLE_MESSAGE_LIMIT){result.statusCode=413;return finish();}
    auto *service=peer->client->getService(BLE_ENDPOINT_SERVICE);if(!service)return finish();
    auto *write=service->getCharacteristic(BLE_ENDPOINT_REQUEST),*read=service->getCharacteristic(BLE_ENDPOINT_RESPONSE);
    if(!write||!read||!peer->client->isConnected())return finish();
    String message;serializeJson(request,message);result.requestStarted=true;
    if(!write->writeValue(reinterpret_cast<const uint8_t *>(message.c_str()),message.length(),true))return finish();
    const uint32_t start=millis();
    while(peer->client->isConnected()&&uint32_t(millis()-start)<3000){
        auto value=read->readValue();JsonDocument response{psramJsonAllocator()};
        if(value.size()<=BLE_MESSAGE_LIMIT&&!deserializeJson(response,value.c_str(),value.size())&&response["v"]==1&&response["id"]==id&&response["code"].is<int>()&&response["data"].is<JsonObject>()){
            result.statusCode=response["code"];serializeJson(response["data"],result.responseBody);return finish();
        }
        vTaskDelay(pdMS_TO_TICKS(50));
    }
    result.statusCode=-11;return finish();
}
}

#else
#include "core/prakiva_ble.h"
namespace prakiva {
bool beginBle(){return true;}
void serviceBle(){}
const char *bleOperation(const String &,JsonObjectConst,JsonObject){return "FEATURE_NOT_COMPILED";}
EndpointBackendResult executeBleRequest(JsonObjectConst,const String &,bool,uint32_t,const String &,const String &){return EndpointBackendResult{};}
}
#endif
