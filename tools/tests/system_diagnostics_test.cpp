#ifdef NDEBUG
#undef NDEBUG
#endif
#include <Arduino.h>
#include <cassert>
#include <Esp.h>
#include <LittleFS.h>
#include <esp_ota_ops.h>
#include <esp_image_format.h>
#include <nvs.h>
#include "core/prakiva_system_diagnostics.h"
#include "core/prakiva_ota.h"
#include "product/prakiva_resource_manager.h"
HostSerial Serial;FakeEsp ESP;FakeLittleFS LittleFS;
static uint64_t now=10000000;static bool mounted=true,nvsReady=true,partitions=true,imagePresent=true,metadataOk=true,transfer=false;
static uint32_t imageLength=2400000;static unsigned metadataReads=0;
static esp_partition_t app[2]={{0x10000,0x640000,"app0"},{0x650000,0x640000,"app1"}},files{0xc90000,0x360000,"spiffs"},nvs{0x9000,0x5000,"nvs"};
static int running=0,boot=1;static FakeIterator iterator;
int64_t esp_timer_get_time(){return now;}
namespace prakiva {DiagnosticResources resourceManager;bool isStorageReady(){return mounted;}OtaInterlockPhase otaInterlockPhase(){return transfer?OtaInterlockPhase::Transfer:OtaInterlockPhase::Normal;}}
namespace prakiva {void appendAuthWorkerDiagnostics(JsonObject out){out["created"]=false;out["sample_available"]=true;}}
int nvs_get_stats(const char *name,nvs_stats_t *out){assert(!strcmp(name,"nvs"));*out={100,400,274,500,5};return nvsReady?ESP_OK:-1;}
const esp_partition_t *esp_partition_find_first(unsigned,unsigned,const char *label){if(!partitions)return nullptr;return !strcmp(label,"nvs")?&nvs:&files;}
esp_partition_iterator_t esp_partition_find(unsigned,unsigned,const char*){if(!partitions)return nullptr;iterator.index=0;return &iterator;}
esp_partition_iterator_t esp_partition_next(esp_partition_iterator_t it){return ++it->index<2?it:nullptr;}
const esp_partition_t *esp_partition_get(esp_partition_iterator_t it){return &app[it->index];}
const esp_partition_t *esp_ota_get_running_partition(){return &app[running];}
const esp_partition_t *esp_ota_get_boot_partition(){return &app[boot];}
const esp_partition_t *esp_ota_get_next_update_partition(const esp_partition_t*){return &app[1-running];}
int esp_partition_read(const esp_partition_t*,size_t,void *out,size_t n){assert(n==1);*static_cast<uint8_t*>(out)=imagePresent?ESP_IMAGE_HEADER_MAGIC:0xff;return ESP_OK;}
int esp_image_get_metadata(const esp_partition_pos_t*,esp_image_metadata_t *out){++metadataReads;out->image_len=imageLength;return metadataOk?ESP_OK:-1;}
int main(){using namespace prakiva;
    beginSystemDiagnostics();JsonDocument snapshot;appendSystemDiagnostics(snapshot.to<JsonObject>());
    assert(snapshot["main_loop"]["max_iteration"].isNull()&&snapshot["main_loop"]["slow_samples"]==0);
    assert(snapshot["storage"]["filesystem"]["free_bytes"]==2900000);
    assert(snapshot["storage"]["nvs"]["partition_bytes"]==0x5000&&snapshot["storage"]["nvs"]["available_entries"]==274&&snapshot["storage"]["nvs"]["free_entries"]==400);
    assert(snapshot["storage"]["firmware_slots"][0]["running"]==true&&snapshot["storage"]["firmware_slots"][1]["boot"]==true&&snapshot["storage"]["firmware_slots"][1]["next_update"]==true);
    assert(snapshot["storage"]["firmware_slots"][0]["remaining_bytes"]==0x640000-imageLength);
    // First-loop stall is identified independently of setup time, and remains in the peak record.
    beginLoopTiming(now);now+=2000;markLoopStage(LoopStage::Acquisition);recordControlDuration(2000);
    beginHttpTiming();now+=1000;
    {ScopedHttpHandlerTiming handler(HttpHandlerKind::Protocol);recordApiOperation("authenticate_owner");
        {ScopedNetworkTiming api(NetworkPhase::ApiProcessing);{ScopedNetworkTiming hash(NetworkPhase::PasswordHash);now+=5600000;}now+=50000;}
        {ScopedNetworkTiming send(NetworkPhase::ResponseSend);now+=40000;}
    }
    now+=8000;endHttpTiming();{ScopedNetworkTiming discovery(NetworkPhase::Discovery);now+=1000;}
    markLoopStage(LoopStage::WifiApi);now+=2000;markLoopStage(LoopStage::Yield);recordLoopDuration(5704000);
    beginLoopTiming(now);now+=5000;markLoopStage(LoopStage::Yield);recordLoopDuration(5000);
    appendSystemDiagnostics(snapshot.to<JsonObject>());JsonObjectConst loop=snapshot["main_loop"];
    assert(loop["samples"]==2&&loop["last_us"]==5000&&loop["average_us"]==2854500&&loop["max_us"]==5704000);
    assert(loop["max_iteration"]["sample"]==1&&loop["max_iteration"]["start_uptime_ms"]==10000&&loop["max_iteration"]["slowest_stage"]=="wifi_api"&&loop["max_iteration"]["slowest_stage_us"]==5700000&&loop["slow_samples"]==1);
    JsonObjectConst network=loop["max_iteration"]["network"];
    assert(network["handler"]=="protocol"&&network["operation"]=="authenticate_owner"&&network["password_hash_us"]==5600000&&network["password_hash_calls"]==1);
    assert(network["handler_entered"]==true);
    assert(network["http_server_us"]==5699000&&network["before_handler_us"]==1000&&network["after_handler_us"]==8000&&network["handler_us"]==5690000&&network["api_processing_us"]==5650000&&network["response_send_us"]==40000&&network["discovery_us"]==1000);
    beginLoopTiming(now);now+=200000;markLoopStage(LoopStage::HistoryFlush);recordLoopDuration(200000);
    appendSystemDiagnostics(snapshot.to<JsonObject>());assert(snapshot["main_loop"]["max_iteration"]["sample"]==1&&snapshot["main_loop"]["last_slow_iteration"]["sample"]==3&&snapshot["main_loop"]["last_slow_iteration"]["slowest_stage"]=="history_flush"&&snapshot["main_loop"]["slow_samples"]==2);
    assert(snapshot["main_loop"]["last_slow_iteration"]["network"]["password_hash_calls"]==0); // No attribution leaks into the next iteration.
    assert(classifyApiOperation("credentials=private")==1&&classifyApiOperation(nullptr)==1);
    for(size_t i=2;i<API_OPERATION_COUNT;++i)assert(classifyApiOperation(apiOperationName(i))==i);
    NetworkProfile incomplete;incomplete.beginHttp(100);incomplete.endHttp(5000100);assert(incomplete.current.phases[static_cast<size_t>(NetworkPhase::HttpServer)]==5000000&&incomplete.current.handler==HttpHandlerKind::None&&incomplete.current.beforeHandlerUs==0);
    // Timing uses 64-bit monotonic microseconds, not the wrapping 32-bit micros counter.
    now=(uint64_t(1)<<33);beginLoopTiming(now);now+=6000000;markLoopStage(LoopStage::WifiApi);recordLoopDuration(6000000);appendSystemDiagnostics(snapshot.to<JsonObject>());assert(snapshot["main_loop"]["max_iteration"]["sample"]==4&&snapshot["main_loop"]["max_iteration"]["start_uptime_ms"]==(uint64_t(1)<<33)/1000);
    // Unavailable counters remain null and never underflow or masquerade as empty storage.
    mounted=false;nvsReady=false;appendSystemDiagnostics(snapshot.to<JsonObject>());assert(snapshot["storage"]["filesystem"]["available"]==false&&snapshot["storage"]["filesystem"]["free_bytes"].isNull()&&snapshot["storage"]["nvs"]["available_entries"].isNull());
    mounted=true;LittleFS.used=LittleFS.total+1;appendSystemDiagnostics(snapshot.to<JsonObject>());assert(snapshot["storage"]["filesystem"]["free_bytes"].isNull());LittleFS.used=100000;
    transfer=true;metadataReads=0;appendSystemDiagnostics(snapshot.to<JsonObject>());assert(metadataReads==1&&snapshot["storage"]["firmware_slots"][1]["image_state"]=="ota_busy"&&snapshot["storage"]["firmware_slots"][1]["image_bytes"].isNull());transfer=false;
    imagePresent=false;metadataReads=0;appendSystemDiagnostics(snapshot.to<JsonObject>());assert(metadataReads==0&&snapshot["storage"]["firmware_slots"][0]["image_state"]=="no_image_header");imagePresent=true;
    imageLength=0x640001;appendSystemDiagnostics(snapshot.to<JsonObject>());assert(snapshot["storage"]["firmware_slots"][0]["remaining_bytes"].isNull());imageLength=2400000;
    metadataOk=false;appendSystemDiagnostics(snapshot.to<JsonObject>());assert(snapshot["storage"]["firmware_slots"][0]["image_bytes"].isNull());metadataOk=true;
    running=1;boot=0;appendSystemDiagnostics(snapshot.to<JsonObject>());assert(snapshot["storage"]["firmware_slots"][1]["running"]==true&&snapshot["storage"]["firmware_slots"][0]["next_update"]==true);
    partitions=false;appendSystemDiagnostics(snapshot.to<JsonObject>());assert(snapshot["storage"]["firmware_slots"].size()==0&&snapshot["storage"]["filesystem"]["available"]==false);
    puts("System diagnostics passed: LittleFS free space/failures, NVS entry/reserve accounting, OTA role/image metadata guards, first-loop and later stall attribution, retained peak/latest-slow records and 64-bit timing.");
}
