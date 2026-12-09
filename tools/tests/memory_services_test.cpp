#ifdef NDEBUG
#undef NDEBUG
#endif
#include <Arduino.h>
#include <ArduinoJson.h>
#include <LittleFS.h>
#include <cassert>
#include "core/prakiva_alerts.h"
#include "core/prakiva_boot_log.h"
#include "core/prakiva_calibration_service.h"
#include "core/prakiva_psram_object.h"
#include "product/prakiva_product_runtime.h"
HostSerial Serial; HostFilesystem hostFilesystem; HostLittleFS LittleFS;
bool hostAllocationFail=false, failJson=false;
int jsonAllocationsUntilFailure=-1;
uint32_t millis(){return 1000;}
namespace prakiva {
struct Allocator:ArduinoJson::Allocator {
    bool fail(){if(failJson||jsonAllocationsUntilFailure==0)return true;if(jsonAllocationsUntilFailure>0)--jsonAllocationsUntilFailure;return false;}
    void *allocate(size_t n)override{return fail()?nullptr:malloc(n);}
    void *reallocate(void *p,size_t n)override{return fail()?nullptr:realloc(p,n);}
    void deallocate(void *p)override{free(p);}
};
ArduinoJson::Allocator *psramJsonAllocator(){static Allocator allocator;return &allocator;}
bool isStorageReady(){return true;}
bool getCurrentUnixTime(uint32_t &now){now=1800000000;return true;}
ComponentRegistry registry;
ComponentRegistry &productComponentRegistry(){return registry;}
}
struct Lifetime { static int alive; Lifetime(){++alive;} ~Lifetime(){--alive;} };
int Lifetime::alive=0;
int main(){using namespace prakiva;
 hostAllocationFail=true;assert(!makePsramObject<Lifetime>());assert(Lifetime::alive==0);
 CalibrationService unavailable;assert(!unavailable.begin());
 hostAllocationFail=false;
 {auto owner=makePsramObject<Lifetime>();assert(owner&&Lifetime::alive==1);auto moved=std::move(owner);assert(!owner&&moved);}
 assert(Lifetime::alive==0);
 assert(beginAlerts());assert(queueAlert("TEST","sensor","first"));
 JsonDocument status;addQueuedAlerts(status.to<JsonObject>());assert(status["alerts"].size()==1);
 hostFilesystem.failWrite=true;assert(!queueAlert("TEST","sensor","failed"));hostFilesystem.failWrite=false;
 status.clear();addQueuedAlerts(status.to<JsonObject>());assert(status["alerts"].size()==1&&status["last_id"]==1);
 failJson=true;assert(!queueAlert("TEST","sensor","allocation failed"));failJson=false;
 assert(queueAlert("TEST","sensor","second"));
 uint32_t removed=0;hostFilesystem.failWrite=true;assert(!acknowledgeAlerts(2,removed)&&removed==0);hostFilesystem.failWrite=false;
 status.clear();addQueuedAlerts(status.to<JsonObject>());assert(status["alerts"].size()==2);
 assert(acknowledgeAlerts(1,removed)&&removed==1);
 assert(beginAlerts());status.clear();addQueuedAlerts(status.to<JsonObject>());assert(status["alerts"].size()==1&&status["alerts"][0]["id"]==2);
 JsonDocument disk;assert(!deserializeJson(disk,*hostFilesystem.files["/alerts.json"]));assert(disk["next_id"]==3);
 const auto original=*hostFilesystem.files["/alerts.json"];bool eventuallyQueued=false;
 for(int allocation=0;allocation<32;++allocation){
   jsonAllocationsUntilFailure=allocation;
   const bool queued=queueAlert("ALLOCATION_TEST",String(std::string(96,'s')),String(std::string(192,'m')));
   jsonAllocationsUntilFailure=-1;
   if(queued){eventuallyQueued=true;break;}
   assert(*hostFilesystem.files["/alerts.json"]==original);
   status.clear();addQueuedAlerts(status.to<JsonObject>());assert(status["alerts"].size()==1&&status["last_id"]==2);
 }
 assert(eventuallyQueued);
 assert(beginBootLog());bootLogInfo("test","PSRAM backed boot log");finishBootLog();
 status.clear();addLastBootLog(status.to<JsonObject>());assert(status["available"]==true&&status["boot_log"]["completed"]==true);
 CalibrationService service;assert(service.begin());String error;
 JsonDocument points;auto array=points.to<JsonArray>();auto point=array.add<JsonObject>();point["raw"]=50;point["reference"]=60;
 assert(service.set("sensor",0,100,array,error));
 SensorValue raw,corrected;raw.valid=true;raw.status=MeasurementStatus::Ok;raw.value.numericValue="50";raw.value.valueType=ValueType::Float64;
 assert(service.correct("sensor",raw,corrected)&&corrected.value.numericValue.toDouble()>59.9);
 point["reference"]=70;failJson=true;assert(!service.set("sensor",0,100,array,error));failJson=false;
 assert(service.correct("sensor",raw,corrected)&&corrected.value.numericValue.toDouble()<60.1);
 hostFilesystem.failWrite=true;assert(!service.clear("sensor",error));hostFilesystem.failWrite=false;
 assert(service.correct("sensor",raw,corrected));assert(service.clear("sensor",error));assert(!service.correct("sensor",raw,corrected));
 puts("Memory services: PSRAM ownership/failure, alert persistence/reload/rollback, boot log and calibration rollback passed.");
}
