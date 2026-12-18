#include "core/prakiva_log.h"
#include "core/prakiva_psram_allocator.h"
#include "product/prakiva_resource_manager.h"
#include "product/prakiva_endpoint_contract.h"
#include "core/prakiva_cycle_settings.h"
#include "core/prakiva_time.h"
#include "core/prakiva_ota.h"
#include "core/prakiva_alerts.h"
#include "transports/prakiva_endpoint_transport.h"
#if defined(ARDUINO)
#include "scripting/prakiva_functions.h"
#endif
#include <cmath>
#include <cstring>
#include <algorithm>
#include <esp_timer.h>

namespace prakiva {
ResourceManager resourceManager;
bool ResourceManager::begin(const ResourceRegistry &registry) {
    if(_ready)return true;
    (void)outEndpointFloodSeconds();(void)inEndpointFloodSeconds(); // Initialize NVS-backed defaults before workers start.
    if(!_entries) _entries=makePsramObject<Entries>();
    if(!_entries) {PRAKIVA_LOGE("ENDPOINTS", "PSRAM allocation failed");return false;}
    _gate=xSemaphoreCreateMutex();if(!_gate)return false;
    _count=0;
    for(size_t i=registry.productCount();i<registry.instanceCount();++i) {
        JsonObjectConst declaration=registry.at(i);
        if(_count>=MAX_RESOURCE_INSTANCES)return false;
        Entry &entry=_entries->values[_count++];entry.owner=this;entry.declaration=declaration;
        entry.id=declaration["id"]|"";
        entry.direction=strcmp(declaration["direction"]|"","in")==0?Direction::In:Direction::Out;
        entry.mutex=xSemaphoreCreateMutex();
        if(!entry.mutex){entry.state="WORKER_ERROR";PRAKIVA_LOGE("ENDPOINTS", "%s: cannot allocate mutex",entry.id);continue;}
        if(entry.direction==Direction::Out&&xTaskCreatePinnedToCore(taskEntry,"endpoint_out",8192,&entry,1,&entry.task,1)!=pdPASS){entry.state="WORKER_ERROR";PRAKIVA_LOGE("ENDPOINTS", "%s: cannot create OUT worker",entry.id);}
    }
    _ready=true;
    PRAKIVA_LOGI("ENDPOINTS", "Ready: %u endpoints; incoming routes and outgoing workers initialized",unsigned(_count));
    return true;
}
void ResourceManager::taskEntry(void *context){runOut(*static_cast<Entry *>(context));}
bool ResourceManager::fresh(const Entry &e)const {
    return endpointFresh(e.valid,uint64_t(esp_timer_get_time())/1000ULL,e.receivedAtMs,e.declaration["stale_after_seconds"]|0U);
}
JsonObjectConst ResourceManager::incomingDeclaration(const char *path)const {
    if(!_ready||!path)return JsonObjectConst();
    for(size_t i=0;i<_count;++i) {
        const auto &entry=_entries->values[i];if(entry.direction!=Direction::In)continue;
        const auto *transport=endpointTransportForProtocol(entry.declaration["protocol"]|"");
        if(transport&&transport->httpRoutes&&!strcmp(entry.declaration["path"]|"",path))return entry.declaration;
    }
    return JsonObjectConst();
}
const char *ResourceManager::submitCommand(const char *id,JsonVariantConst value,uint32_t &sequence,JsonVariantConst arguments) {
    if(_debugPaused)return "DEBUG_ACTIVE";
    if(!_ready)return "RESOURCE_NOT_READY";
    if(otaActivationPending()||otaTrialPending())return "OTA_BUSY";
    for(size_t i=0;i<_count;++i) {
        Entry &e=_entries->values[i];if(!id||strcmp(e.id,id))continue;
        if(e.direction!=Direction::Out)return "RESOURCE_DIRECTION_INVALID";
        if(!e.task||!e.mutex)return "RESOURCE_NOT_READY";
        if(!arguments.isUnbound()&&!arguments.is<JsonObjectConst>())return "INVALID_ARGUMENTS";
        if(!value.isUnbound()&&!arguments.isUnbound())return "INVALID_ARGUMENTS";
        JsonDocument supplied{psramJsonAllocator()},merged{psramJsonAllocator()};
        supplied.to<JsonObject>();
        if(arguments.is<JsonObjectConst>())supplied.set(arguments);
        if(!value.isUnbound()) {
            const char *field=e.declaration["command_field"]|"";
            if(!*field||(!value.is<double>()&&!value.is<bool>())||!std::isfinite(value.as<double>()))return "INVALID_ARGUMENTS";
            const char *type=e.declaration["arguments"][field]|"";
            if(!strcmp(type,"bool")) {double number=value.as<double>();if(number!=0&&number!=1)return "INVALID_ARGUMENTS";supplied[field]=number!=0;}
            else if(!strcmp(type,"int")) {double number=value.as<double>();if(std::floor(number)!=number||std::abs(number)>9007199254740991.0)return "INVALID_ARGUMENTS";supplied[field]=static_cast<int64_t>(number);}
            else supplied[field].set(value);
        }
        std::string error;
        if(supplied.overflowed()||!endpointArguments(e.declaration,supplied.as<JsonObjectConst>(),merged,error)||measureJson(merged)>ENDPOINT_BODY_LIMIT)return "INVALID_ARGUMENTS";
        if(xSemaphoreTake(e.mutex,0)!=pdTRUE)return "RESOURCE_BUSY";
        if(e.busy){xSemaphoreGive(e.mutex);return "RESOURCE_BUSY";}
        e.pendingArguments="";serializeJson(supplied,e.pendingArguments);
        e.pendingDebugRequest="";
        e.busy=true;e.automatic=false;e.state=e.commandStatus="QUEUED";sequence=++e.sequence;
        xSemaphoreGive(e.mutex);xTaskNotifyGive(e.task);return nullptr;
    }
    return "RESOURCE_NOT_FOUND";
}
bool ResourceManager::reserveOutgoing(Entry &e) {
    if(xSemaphoreTake(_gate,0)!=pdTRUE)return false;
    if(_debugPaused&&!_debugAcquiring){xSemaphoreGive(_gate);return false;}
    const uint32_t now=millis(),seconds=outEndpointFloodSeconds();
    bool allowed=false;
    if(!endpointCooldownRemaining(_sentOut,now,_lastOut,seconds*1000UL))for(size_t offset=0;offset<_count;++offset) {
        const size_t index=(_nextOut+offset)%_count;Entry &candidate=_entries->values[index];
        if(candidate.direction!=Direction::Out||!candidate.mutex||xSemaphoreTake(candidate.mutex,0)!=pdTRUE)continue;
        const uint32_t own=std::max<uint32_t>(seconds,candidate.declaration["flood_control_seconds"]|0U)*1000UL;
        const bool eligible=candidate.busy&&!strcmp(candidate.commandStatus,"QUEUED")&&!endpointCooldownRemaining(candidate.attempted,now,candidate.lastAttempt,own);
        xSemaphoreGive(candidate.mutex);
        if(!eligible)continue;
        allowed=&candidate==&e;
        if(allowed){_lastOut=now;_sentOut=true;_nextOut=(index+1)%_count;}
        break;
    }
    xSemaphoreGive(_gate);return allowed;
}
void ResourceManager::runOut(Entry &e) {
    String request="{}",schema="{}";
    if(!e.declaration["request"].isNull()){request="";serializeJson(e.declaration["request"],request);}
    if(!e.declaration["arguments"].isNull()){schema="";serializeJson(e.declaration["arguments"],schema);}
    uint8_t failures=0;bool fault=false;
    for(;;) {
        ulTaskNotifyTake(pdTRUE,pdMS_TO_TICKS(50));
        xSemaphoreTake(e.mutex,portMAX_DELAY);
        const bool work=e.busy;
        xSemaphoreGive(e.mutex);
        if(!work)continue;
        if(!e.owner->reserveOutgoing(e))continue;
        xSemaphoreTake(e.mutex,portMAX_DELAY);
        if(!e.busy||strcmp(e.commandStatus,"QUEUED")){xSemaphoreGive(e.mutex);continue;}
        const uint32_t connectionGeneration=e.connectionGeneration;
        const String arguments=e.pendingArguments;
        const String debugRequest=e.pendingDebugRequest;
        e.pendingDebugRequest="";
        e.attempted=true;e.lastAttempt=millis();e.lastPoll=e.lastAttempt;e.polled=true;++e.attempts;
        e.state=e.commandStatus="RUNNING";
        xSemaphoreGive(e.mutex);
        EndpointExchangeResult result;const char *state="OTA_BUSY";
        if(!otaActivationPending()&&!otaTrialPending()) {
            uint32_t now=0;bool valid=getCurrentUnixTime(now);
            result=executeEndpointTransport({e.declaration,debugRequest.isEmpty()?request:debugRequest,valid,now,arguments,schema});
            state=result.failureState;
        }
        const bool transportOk=result.succeeded;
        JsonDocument next{psramJsonAllocator()};bool dataOk=false;
        const bool hasData=e.declaration["returns"].size()>0;
        if(transportOk) {
            state="AVAILABLE";
            if(hasData) {
                JsonDocument response{psramJsonAllocator()};
                dataOk=result.responseBody.length()<=ENDPOINT_BODY_LIMIT&&!deserializeJson(response,result.responseBody,DeserializationOption::NestingLimit(10))&&response.is<JsonObject>()&&endpointValues(e.declaration["returns"],response.as<JsonObjectConst>(),next);
                if(!dataOk)state="INVALID_RESPONSE";
            }
        }
        bool success=transportOk&&(!hasData||dataOk);
        xSemaphoreTake(e.mutex,portMAX_DELAY);
        // An old-link completion cannot restore a cache or acknowledgement after loss.
        if(connectionGeneration!=e.connectionGeneration){success=false;dataOk=false;state="CONNECTION_CHANGED";}
        e.state=state;e.httpCode=result.statusCode;e.valid=dataOk;e.busy=false;
        e.commandStatus=success?"SUCCEEDED":"FAILED";
        if(!e.automatic){e.completedSequence=e.sequence;e.completedSuccess=success;}
        ++(success?e.successes:e.failures);if(result.timedOut)++e.timeouts;
        e.lastDuration=millis()-e.lastAttempt;e.maxDuration=std::max(e.maxDuration,e.lastDuration);
        if(success){e.succeeded=true;e.lastSuccess=millis();}
        if(dataOk){e.receivedSample=true;e.values=std::move(next);e.receivedAtMs=uint64_t(esp_timer_get_time())/1000ULL;if(!getCurrentUnixTime(e.sampleTime))e.sampleTime=0;++e.sampleSequence;}
        xSemaphoreGive(e.mutex);
        if(success){if(fault)queueAlert("ENDPOINT_RECOVERED",e.id,"Endpoint communication recovered");fault=false;failures=0;}
        else if(strcmp(state,"OTA_BUSY")&&strcmp(state,"DEPENDENCY_UNAVAILABLE")&&!fault&&++failures>=3){fault=true;queueAlert("ENDPOINT_FAILED",e.id,"Three consecutive endpoint exchanges failed");}
    }
}
void ResourceManager::retireIncoming(JsonObjectConst configuration) {
    for(size_t i=0;i<_count;++i) {
        Entry &e=_entries->values[i];if(e.direction!=Direction::In||!e.mutex)continue;
        JsonDocument active{psramJsonAllocator()};active.set(e.declaration);
        // Registry metadata is not part of the persisted endpoint declaration.
        for(const char *key:{"id","type","origin"})active.remove(key);
        const bool changed=active.as<JsonVariantConst>()!=configuration["user_resources"][e.id];
        xSemaphoreTake(e.mutex,portMAX_DELAY);e.retired=changed;
        if(changed){e.valid=false;e.state="RETIRED";}
        xSemaphoreGive(e.mutex);
    }
}
int ResourceManager::admitIncoming(const char *path,uint32_t &retryMs){
 retryMs=0;if(_debugPaused)return 423;
 for(size_t i=0;i<_count;++i){Entry &e=_entries->values[i];if(e.direction==Direction::In&&path&&!strcmp(e.declaration["path"]|"",path))return admitEntry(e,retryMs);}
 return 404;
}
int ResourceManager::admitEntry(Entry &e,uint32_t &retryMs){
 retryMs=0;if(_debugPaused)return 423;
        if(!e.mutex||!_gate)return 503;
        if(otaActivationPending()||otaTrialPending())return 503;
        if(e.retired)return 410;
        if(xSemaphoreTake(_gate,0)!=pdTRUE)return 503;
        const uint32_t now=millis();
        retryMs=std::max(endpointCooldownRemaining(_receivedIn,now,_lastIn,inEndpointFloodSeconds()*1000UL),endpointCooldownRemaining(e.attempted,now,e.lastAttempt,std::max<uint32_t>(inEndpointFloodSeconds(),e.declaration["flood_control_seconds"]|0U)*1000UL));
        if(retryMs){xSemaphoreGive(_gate);return 429;}
        if(xSemaphoreTake(e.mutex,0)!=pdTRUE){xSemaphoreGive(_gate);return 503;}
        _lastIn=now;_receivedIn=true;e.lastAttempt=now;e.attempted=true;++e.attempts;
        xSemaphoreGive(e.mutex);xSemaphoreGive(_gate);return 0;
}
int ResourceManager::receive(const char *path,const char *protocol,const char *key,const String &body,JsonDocument &response,uint32_t &retryMs,bool admitted){
 response.clear();retryMs=0;
 for(size_t i=0;i<_count;++i){Entry &e=_entries->values[i];if(e.direction==Direction::In&&path&&!strcmp(e.declaration["path"]|"",path))return receiveEntry(e,protocol,key,body,response,retryMs,admitted,false);}
 response["error"]="NOT_FOUND";return 404;
}
int ResourceManager::receiveTransport(const char *id,const char *protocol,const String &body,JsonDocument &response,uint32_t &retryMs){
 response.clear();retryMs=0;
 const auto *transport=endpointTransportForProtocol(protocol);
 if(!transport||!transport->compiled||transport->httpRoutes){response["error"]="INVALID_TRANSPORT";return 400;}
 for(size_t i=0;i<_count;++i){Entry &e=_entries->values[i];if(e.direction==Direction::In&&id&&!strcmp(e.id,id))return receiveEntry(e,protocol,"",body,response,retryMs,false,true);}
 response["error"]="NOT_FOUND";return 404;
}
int ResourceManager::receiveEntry(Entry &e,const char *protocol,const char *key,const String &body,JsonDocument &response,uint32_t &retryMs,bool admitted,bool authenticated){
 response.clear();retryMs=0;
 const auto fail=[&](int code,const char *message){response["error"]=message;return code;};
 if(_debugPaused)return fail(423,"DEBUG_ACTIVE");
        if(strcmp(e.declaration["protocol"]|"",protocol))return fail(405,"METHOD_NOT_ALLOWED");
        if(!admitted){const int code=admitEntry(e,retryMs);if(code)return fail(code,code==429?"FLOOD_CONTROL":code==410?"ENDPOINT_RETIRED":"ENDPOINT_UNAVAILABLE");}
        if(e.retired)return fail(410,"ENDPOINT_RETIRED");
        const uint32_t now=millis();
        if(xSemaphoreTake(e.mutex,0)!=pdTRUE)return fail(503,"BUSY");
        const auto reject=[&](int code,const char *reason){++e.failures;e.httpCode=code;e.lastDuration=millis()-e.lastAttempt;e.maxDuration=std::max(e.maxDuration,e.lastDuration);xSemaphoreGive(e.mutex);return fail(code,reason);};
        if(!authenticated&&!endpointSecretMatches(e.declaration["secret_key"]|"",key))return reject(401,"UNAUTHENTICATED");
        if(body.length()>ENDPOINT_BODY_LIMIT)return reject(413,"PAYLOAD_TOO_LARGE");
        JsonDocument input{psramJsonAllocator()},next{psramJsonAllocator()};
        if(deserializeJson(input,body,DeserializationOption::NestingLimit(4))||!input.is<JsonObject>()||!endpointValues(e.declaration["returns"],input.as<JsonObjectConst>(),next,true))return reject(400,"INVALID_BUSINESS_DATA");
        JsonDocument functionResponse{psramJsonAllocator()};
#if defined(ARDUINO)
        const char *responseFunction=e.declaration["response_function"]|"";
        if(*responseFunction&&!copyFunctionResult(responseFunction,functionResponse))return reject(503,"RESPONSE_UNAVAILABLE");
#endif
        e.valid=e.declaration["returns"].size()>0;
        if(e.valid){e.receivedSample=true;e.values=std::move(next);e.receivedAtMs=uint64_t(esp_timer_get_time())/1000ULL;++e.sampleSequence;if(!getCurrentUnixTime(e.sampleTime))e.sampleTime=0;}
        e.lastSuccess=now;e.succeeded=true;++e.successes;e.state="AVAILABLE";e.httpCode=200;
        ++e.acceptedIncoming; // Includes accepted action-only calls; not rejected requests.
        e.lastDuration=millis()-e.lastAttempt;e.maxDuration=std::max(e.maxDuration,e.lastDuration);
        response.set(e.declaration["response"].as<JsonObjectConst>());for(JsonPairConst field:functionResponse.as<JsonObjectConst>())response[field.key()].set(field.value());response["accepted"]=true;response["sample_sequence"]=e.sampleSequence;
        xSemaphoreGive(e.mutex);return 200;
}
bool ResourceManager::outBusy()const {
    for(size_t i=0;i<_count;++i){const Entry &e=_entries->values[i];if(e.direction!=Direction::Out||!e.mutex)continue;
        if(xSemaphoreTake(e.mutex,0)!=pdTRUE)return true;
        bool busy=e.busy&&!e.automatic;xSemaphoreGive(e.mutex);if(busy)return true;}
    return false;
}
bool ResourceManager::readNumeric(const char *id,const char *field,double &value,uint32_t &timestamp)const {
    if(!_ready||!id||!field)return false;
    for(size_t i=0;i<_count;++i){const Entry &e=_entries->values[i];if(strcmp(e.id,id)||!e.mutex)continue;
        if(xSemaphoreTake(e.mutex,pdMS_TO_TICKS(20))!=pdTRUE)return false;
        JsonVariantConst v=e.values[field];bool ok=fresh(e)&&(v.is<double>()||v.is<bool>());
        if(ok){value=v.is<bool>()?(v.as<bool>()?1.0:0.0):v.as<double>();timestamp=e.sampleTime;}
        xSemaphoreGive(e.mutex);return ok;}
    return false;
}
void ResourceManager::acquisitionCycle() {
    if(_debugPaused&&!_debugAcquiring)return;
    if(!_ready)return;
    for(size_t i=0;i<_count;++i){Entry &e=_entries->values[i];
        if(e.direction!=Direction::Out||!e.mutex||xSemaphoreTake(e.mutex,0)!=pdTRUE)continue;
        const uint32_t poll=e.declaration["poll_interval_seconds"]|0U;
        if(!e.retired&&!e.busy&&poll&&(!e.polled||uint32_t(millis()-e.lastPoll)>=poll*1000UL)){
            e.busy=true;e.automatic=true;e.pendingArguments="{}";e.pendingDebugRequest="";e.commandStatus=e.state="QUEUED";
            // Deadline is measured from this cycle; missed opportunities do not queue.
            e.lastPoll=millis();e.polled=true;
        }
        xSemaphoreGive(e.mutex);
    }
}
bool ResourceManager::pauseForDebug() {
    if(!_ready)return false;
    if(xSemaphoreTake(_gate,0)!=pdTRUE)return false;
    bool idle=true;
    for(size_t i=0;i<_count;++i){auto &e=_entries->values[i];if(e.direction!=Direction::Out)continue;
        if(!e.mutex||xSemaphoreTake(e.mutex,0)!=pdTRUE){idle=false;break;}
        const bool busy=e.busy;xSemaphoreGive(e.mutex);if(busy){idle=false;break;}
    }
    if(idle){_debugPaused=true;_debugAcquiring=false;}
    xSemaphoreGive(_gate);return idle;
}
void ResourceManager::resumeAfterDebug(){if(!_gate)return;xSemaphoreTake(_gate,portMAX_DELAY);_debugPaused=false;_debugAcquiring=false;xSemaphoreGive(_gate);}
void ResourceManager::beginDebugAcquisition(){xSemaphoreTake(_gate,portMAX_DELAY);_debugAcquiring=true;xSemaphoreGive(_gate);acquisitionCycle();}
bool ResourceManager::finishDebugAcquisition(){
    if(!_gate)return false;
    if(xSemaphoreTake(_gate,0)!=pdTRUE)return false;
    bool idle=true;
    for(size_t i=0;i<_count;++i){auto &e=_entries->values[i];if(e.direction!=Direction::Out)continue;
        if(!e.mutex||xSemaphoreTake(e.mutex,0)!=pdTRUE){idle=false;break;}
        bool busy=e.busy;xSemaphoreGive(e.mutex);if(busy){idle=false;break;}}
    if(idle)_debugAcquiring=false;
    xSemaphoreGive(_gate);return idle;
}
void ResourceManager::cancelDebugAcquisition(){
    xSemaphoreTake(_gate,portMAX_DELAY);_debugAcquiring=false;
    for(size_t i=0;i<_count;++i){auto &e=_entries->values[i];if(e.direction!=Direction::Out||!e.mutex)continue;
        xSemaphoreTake(e.mutex,portMAX_DELAY);
        if(e.busy&&!strcmp(e.commandStatus,"QUEUED")){e.busy=false;e.pendingDebugRequest="";e.state=e.commandStatus="DEBUG_CANCELLED";}
        xSemaphoreGive(e.mutex);
    }
    xSemaphoreGive(_gate);
}
const char *ResourceManager::submitDebugRequest(const char *id,JsonObjectConst frozenRequest){
    if(!_ready||!_debugPaused)return "DEBUG_NOT_ACTIVE";
    String settings;serializeJson(frozenRequest,settings);
    if(!settings.length())return "OUT_OF_MEMORY";
    if(xSemaphoreTake(_gate,0)!=pdTRUE)return "RESOURCE_BUSY";
    if(_debugAcquiring){xSemaphoreGive(_gate);return "RESOURCE_BUSY";}
    for(size_t i=0;i<_count;++i){auto &e=_entries->values[i];if(strcmp(e.id,id))continue;
        if(e.direction!=Direction::Out||!e.mutex||!e.task){xSemaphoreGive(_gate);return "RESOURCE_NOT_READY";}
        if(xSemaphoreTake(e.mutex,0)!=pdTRUE){xSemaphoreGive(_gate);return "RESOURCE_BUSY";}
        if(e.busy){xSemaphoreGive(e.mutex);xSemaphoreGive(_gate);return "RESOURCE_BUSY";}
        e.pendingArguments="{}";e.pendingDebugRequest=std::move(settings);e.busy=true;e.automatic=false;
        e.state=e.commandStatus="QUEUED";++e.sequence;_debugAcquiring=true;
        xSemaphoreGive(e.mutex);xSemaphoreGive(_gate);xTaskNotifyGive(e.task);return nullptr;
    }
    xSemaphoreGive(_gate);return "RESOURCE_NOT_FOUND";
}
bool ResourceManager::copyValues(const char *id,JsonDocument &target,uint32_t *timestamp,JsonObject status,JsonObject sample)const {
    if(!status.isNull()){status["received"]=false;status["valid"]=false;status["busy"]=false;status["state"]="UNAVAILABLE";}
    if(!_ready||!id)return false;
    for(size_t i=0;i<_count;++i){const Entry &e=_entries->values[i];if(strcmp(e.id,id)||!e.mutex)continue;
        if(xSemaphoreTake(e.mutex,0)!=pdTRUE)return false;
        const bool usable=fresh(e);
        bool ok=usable&&target.set(e.values.as<JsonVariantConst>());
        if(ok&&!sample.isNull()) {
            sample["sequence"]=e.sampleSequence;sample["captured_at_ms"]=e.receivedAtMs;
            sample["freshness_limit_ms"]=(e.declaration["stale_after_seconds"]|0U)*1000UL;
        }
        if(!status.isNull()){
            status["sequence"]=e.direction==Direction::In?e.acceptedIncoming:e.sampleSequence;
            status["received"]=e.receivedSample;status["valid"]=ok;status["busy"]=e.busy;
            status["state"]=e.valid&&!usable?"STALE":e.state;
            if(usable&&!ok)status["state"]="UNAVAILABLE";
        }
        if(ok&&timestamp)*timestamp=e.sampleTime;
        xSemaphoreGive(e.mutex);return ok;}
    return false;
}
void ResourceManager::invalidateTransportConnection(const char *transportId,const char *connectionId) {
    if(!_ready||!transportId||!connectionId)return;
    for(size_t i=0;i<_count;++i){Entry &e=_entries->values[i];
        const auto *transport=endpointTransportForProtocol(e.declaration["protocol"]|"");
        if(!e.mutex||!transport||strcmp(transport->id,transportId)||!*transport->connectionField||strcmp(e.declaration[transport->connectionField]["connection_id"]|"",connectionId))continue;
        xSemaphoreTake(e.mutex,portMAX_DELAY);
        ++e.connectionGeneration;e.valid=false;e.completedSuccess=false;
        // Cancel work which has not started; the owner must reassert its current intent.
        if(e.busy&&!strcmp(e.commandStatus,"QUEUED")){
            e.busy=false;e.pendingArguments="";e.pendingDebugRequest="";
            if(!e.automatic)e.completedSequence=e.sequence;
            e.commandStatus="FAILED";
        }
        e.state="DISCONNECTED";
        xSemaphoreGive(e.mutex);
    }
}
bool ResourceManager::commandCompleted(const char *id,uint32_t sequence,bool &success)const {
    for(size_t i=0;i<_count;++i){const Entry &e=_entries->values[i];if(!id||strcmp(e.id,id)||e.direction!=Direction::Out||!e.mutex)continue;
        if(xSemaphoreTake(e.mutex,pdMS_TO_TICKS(20))!=pdTRUE)return false;
        bool done=e.completedSequence==sequence||e.sequence!=sequence;success=e.completedSequence==sequence&&e.completedSuccess;xSemaphoreGive(e.mutex);return done;}
    return false;
}
bool ResourceManager::appendStatus(const char *id,JsonObject target)const {
    if(!_ready||!id)return false;
    for(size_t i=0;i<_count;++i){const Entry &e=_entries->values[i];if(strcmp(e.id,id))continue;
        if(e.mutex&&xSemaphoreTake(e.mutex,pdMS_TO_TICKS(20))!=pdTRUE)return false;
        target["state"]=e.valid&&!fresh(e)?"STALE":e.state;target["execution_enabled"]=!e.retired&&e.mutex&&(e.direction==Direction::In||e.task);
        target["busy"]=e.busy;target["valid"]=fresh(e);target["sample_sequence"]=e.sampleSequence;target["sample_timestamp"]=e.sampleTime;
        target["has_business_data"]=e.declaration["returns"].size()>0;
        target["flood_control_seconds"]=std::max<uint32_t>(e.direction==Direction::In?inEndpointFloodSeconds():outEndpointFloodSeconds(),e.declaration["flood_control_seconds"]|0U);
        target["poll_interval_seconds"]=e.declaration["poll_interval_seconds"]|0U;
        if(e.attempted){target["last_attempt_ms"]=e.lastAttempt;target["last_http_code"]=e.httpCode;}else {target["last_attempt_ms"]=nullptr;target["last_http_code"]=nullptr;}
        if(e.succeeded)target["last_success_ms"]=e.lastSuccess;else target["last_success_ms"]=nullptr;
        if(e.sampleSequence)target["values"].set(e.values.as<JsonVariantConst>());else target["values"]=nullptr;
        if(e.direction==Direction::Out){target["command_status"]=e.commandStatus;target["command_sequence"]=e.sequence;}
        if(e.mutex)xSemaphoreGive(e.mutex);
        return true;}
    return false;
}
void ResourceManager::appendDiagnostics(JsonArray target)const {
    for(size_t i=0;i<_count;++i){const Entry &e=_entries->values[i];JsonObject o=target.add<JsonObject>();o["id"]=e.id;
        if(!e.mutex||xSemaphoreTake(e.mutex,0)!=pdTRUE){o["sample_available"]=false;continue;}
        o["sample_available"]=true;o["attempts"]=e.attempts;o["successes"]=e.successes;o["failures"]=e.failures;o["timeouts"]=e.timeouts;
        o["last_duration_ms"]=e.lastDuration;o["max_duration_ms"]=e.maxDuration;
        xSemaphoreGive(e.mutex);if(e.task)o["stack_min_free_bytes"]=uxTaskGetStackHighWaterMark(e.task);else o["stack_min_free_bytes"]=nullptr;}
}
void ResourceManager::printDiagnostics()const {
#if PRAKIVA_LOG_LEVEL >= 4
    for(size_t i=0;i<_count;++i){const Entry &e=_entries->values[i];if(!e.mutex||xSemaphoreTake(e.mutex,0)!=pdTRUE)continue;
        const auto attempts=e.attempts,failures=e.failures;xSemaphoreGive(e.mutex);
        PRAKIVA_LOGD("ENDPOINT", "%s attempts=%llu failures=%llu",e.id,(unsigned long long)attempts,(unsigned long long)failures);}
#endif
}
}
