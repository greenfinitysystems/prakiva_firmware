#include "core/prakiva_log.h"
#include "core/prakiva_system_diagnostics.h"
#include "product/prakiva_resource_manager.h"
#include "core/prakiva_storage.h"
#include "core/prakiva_ota.h"
#include "core/prakiva_auth_worker.h"
#include <Arduino.h>
#include <Esp.h>
#include <LittleFS.h>
#include <nvs.h>
#include <esp_partition.h>
#include <esp_ota_ops.h>
#include <esp_image_format.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <esp_heap_caps.h>
namespace prakiva {
namespace {
struct Timing {
    uint64_t count = 0, total = 0, last = 0, maximum = 0;
    void record(uint64_t us) { ++count; total += us; last = us; if (us > maximum) maximum = us; }
    void append(JsonObject o) const {
        o["samples"] = count; o["last_us"] = last;
        o["average_us"] = count ? total / count : 0; o["max_us"] = maximum;
    }
};
// Accessed exclusively by the Arduino loop task, including synchronous API handling.
Timing control, loop;
LoopProfile loopProfile;
TaskHandle_t loopTask = nullptr;
esp_reset_reason_t reason = ESP_RST_UNKNOWN;
#if PRAKIVA_LOG_LEVEL >= 4
uint64_t lastPrint = 0;
#endif
const char *resetName() {
    switch (reason) {
        case ESP_RST_POWERON: return "POWER_ON";
        case ESP_RST_EXT: return "EXTERNAL";
        case ESP_RST_SW: return "SOFTWARE";
        case ESP_RST_PANIC: return "PANIC";
        case ESP_RST_INT_WDT: return "INTERRUPT_WATCHDOG";
        case ESP_RST_TASK_WDT: return "TASK_WATCHDOG";
        case ESP_RST_WDT: return "WATCHDOG";
        case ESP_RST_DEEPSLEEP: return "DEEP_SLEEP";
        case ESP_RST_BROWNOUT: return "BROWNOUT";
        case ESP_RST_SDIO: return "SDIO";
        default: return "UNKNOWN";
    }
}
void memory(JsonObject o, uint32_t caps) {
    multi_heap_info_t info{};
    heap_caps_get_info(&info, caps);
    o["total_bytes"] = heap_caps_get_total_size(caps);
    o["free_bytes"] = info.total_free_bytes;
    o["allocated_bytes"] = info.total_allocated_bytes;
    o["minimum_free_bytes"] = info.minimum_free_bytes;
    o["largest_free_block_bytes"] = info.largest_free_block;
}
void appendIteration(JsonVariant target,const LoopIteration &iteration) {
    if(!iteration.sample){target.set(nullptr);return;}
    JsonObject o=target.to<JsonObject>();
    o["sample"]=iteration.sample;o["start_uptime_ms"]=iteration.startUs/1000;
    o["duration_us"]=iteration.durationUs;
    o["slowest_stage"]=loopStageName(iteration.slowest);
    o["slowest_stage_us"]=iteration.slowest<LOOP_STAGE_COUNT?iteration.stages[iteration.slowest]:0;
    JsonObject stages=o["stages_us"].to<JsonObject>();
    for(size_t i=0;i<LOOP_STAGE_COUNT;++i)stages[loopStageName(i)]=iteration.stages[i];
    const auto &trace=iteration.network;JsonObject network=o["network"].to<JsonObject>();
    network["handler"]=httpHandlerName(trace.handler);network["operation"]=apiOperationName(trace.operation);
    network["handler_entered"]=trace.handlerEntered;
    for(size_t i=0;i<NETWORK_PHASE_COUNT;++i)network[networkPhaseName(i)]=trace.phases[i];
    network["handler_us"]=trace.handlerUs;network["before_handler_us"]=trace.beforeHandlerUs;network["after_handler_us"]=trace.afterHandlerUs;
    network["password_hash_calls"]=trace.passwordCalls;
}
bool samePartition(const esp_partition_t *a,const esp_partition_t *b) {return a&&b&&a->address==b->address;}
void appendStorage(JsonObject o) {
    o["flash_bytes"]=ESP.getFlashChipSize();
    const auto *files=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_ANY,STORAGE_PARTITION_LABEL);
    JsonObject fs=o["filesystem"].to<JsonObject>();fs["label"]=STORAGE_PARTITION_LABEL;fs["format"]="LittleFS";
    fs["partition_bytes"]=files?files->size:0;fs["available"]=false;
    fs["total_bytes"]=nullptr;fs["used_bytes"]=nullptr;fs["free_bytes"]=nullptr;
    if(files&&isStorageReady()) {
        const size_t total=LittleFS.totalBytes(),used=LittleFS.usedBytes();
        if(total&&used<=total&&total<=files->size){fs["available"]=true;fs["total_bytes"]=total;fs["used_bytes"]=used;fs["free_bytes"]=total-used;}
    }
    const auto *settings=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_NVS,"nvs");
    JsonObject nvs=o["nvs"].to<JsonObject>();nvs["label"]="nvs";nvs["partition_bytes"]=settings?settings->size:0;
    nvs_stats_t stats{};const bool nvsOk=settings&&nvs_get_stats("nvs",&stats)==ESP_OK;
    nvs["available"]=nvsOk;
    for(const char *key:{"used_entries","free_entries","available_entries","total_entries","namespace_count"})nvs[key]=nullptr;
    if(nvsOk){nvs["used_entries"]=stats.used_entries;nvs["free_entries"]=stats.free_entries;nvs["available_entries"]=stats.available_entries;nvs["total_entries"]=stats.total_entries;nvs["namespace_count"]=stats.namespace_count;}
    const auto *running=esp_ota_get_running_partition(),*boot=esp_ota_get_boot_partition(),*update=esp_ota_get_next_update_partition(nullptr);
    const bool otaBusy=otaInterlockPhase()!=OtaInterlockPhase::Normal;
    JsonArray slots=o["firmware_slots"].to<JsonArray>();
    for(auto iterator=esp_partition_find(ESP_PARTITION_TYPE_APP,ESP_PARTITION_SUBTYPE_ANY,nullptr);iterator;iterator=esp_partition_next(iterator)) {
        const auto *part=esp_partition_get(iterator);if(!part)continue;
        JsonObject slot=slots.add<JsonObject>();slot["label"]=part->label;slot["address"]=part->address;slot["capacity_bytes"]=part->size;
        const bool active=samePartition(part,running);
        slot["running"]=active;slot["boot"]=samePartition(part,boot);slot["next_update"]=samePartition(part,update);
        slot["image_bytes"]=nullptr;slot["remaining_bytes"]=nullptr;slot["image_state"]="unavailable";
        // Do not inspect a slot being written/staged, hash images, or perform OTA validation.
        if(otaBusy&&!active){slot["image_state"]="ota_busy";continue;}
        uint8_t magic=0;
        if(esp_partition_read(part,0,&magic,sizeof(magic))!=ESP_OK)continue;
        if(magic!=ESP_IMAGE_HEADER_MAGIC){slot["image_state"]="no_image_header";continue;}
        esp_partition_pos_t position{};position.offset=part->address;position.size=part->size;
        esp_image_metadata_t metadata{};
        if(esp_image_get_metadata(&position,&metadata)==ESP_OK&&metadata.image_len&&metadata.image_len<=part->size) {
            slot["image_state"]="metadata_read";slot["image_bytes"]=metadata.image_len;
            slot["remaining_bytes"]=part->size-metadata.image_len;
        }
    }
}
}
void beginSystemDiagnostics() {
    reason = esp_reset_reason(); loopTask = xTaskGetCurrentTaskHandle();
    PRAKIVA_LOGI("DIAGNOSTICS", "Reset reason: %s (%d)", resetName(), int(reason));
}
void recordControlDuration(uint64_t us) { control.record(us); }
void beginLoopTiming(uint64_t nowUs) {loopProfile.begin(nowUs);}
void markLoopStage(LoopStage stage) {loopProfile.mark(stage,esp_timer_get_time());}
void recordNetworkPhase(NetworkPhase phase,uint64_t us){loopProfile.network.add(phase,us);}
void beginHttpTiming(){loopProfile.network.beginHttp(esp_timer_get_time());}
void endHttpTiming(){loopProfile.network.endHttp(esp_timer_get_time());}
void identifyHttpHandler(HttpHandlerKind kind){loopProfile.network.identify(kind);}
void recordApiOperation(const char *operation){loopProfile.network.current.operation=classifyApiOperation(operation);}
ScopedNetworkTiming::ScopedNetworkTiming(NetworkPhase value):phase(value),started(esp_timer_get_time()){}
ScopedNetworkTiming::~ScopedNetworkTiming(){recordNetworkPhase(phase,esp_timer_get_time()-started);}
ScopedHttpHandlerTiming::ScopedHttpHandlerTiming(HttpHandlerKind kind){loopProfile.network.beginHandler(kind,esp_timer_get_time());}
ScopedHttpHandlerTiming::~ScopedHttpHandlerTiming(){loopProfile.network.endHandler(esp_timer_get_time());}
void recordLoopDuration(uint64_t us) { loop.record(us);loopProfile.finish(us,loop.count); }
void appendSystemDiagnostics(JsonObject o) {
    o["uptime_ms"] = uint64_t(esp_timer_get_time()) / 1000;
    o["reset_reason"] = resetName(); o["reset_reason_code"] = int(reason);
    memory(o["internal_heap"].to<JsonObject>(), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    memory(o["psram"].to<JsonObject>(), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    control.append(o["control_processing"].to<JsonObject>());
    loop.append(o["main_loop"].to<JsonObject>());
    JsonObject loopInfo=o["main_loop"].as<JsonObject>();
    loopInfo["slow_threshold_us"]=LoopProfile::SLOW_THRESHOLD_US;loopInfo["slow_samples"]=loopProfile.slowCount;
    appendIteration(loopInfo["max_iteration"].to<JsonVariant>(),loopProfile.maximum);
    appendIteration(loopInfo["last_slow_iteration"].to<JsonVariant>(),loopProfile.lastSlow);
    appendStorage(o["storage"].to<JsonObject>());
    appendAuthWorkerDiagnostics(o["authentication_worker"].to<JsonObject>());
    if (loopTask) o["loop_stack_min_free_bytes"] = uxTaskGetStackHighWaterMark(loopTask);
    else o["loop_stack_min_free_bytes"] = nullptr;
    resourceManager.appendDiagnostics(o["resources"].to<JsonArray>());
}
void printSystemDiagnosticsPeriodically() {
#if PRAKIVA_LOG_LEVEL >= 4
    const uint64_t now = uint64_t(esp_timer_get_time()) / 1000;
    if (now - lastPrint < 30000) return;
    lastPrint = now;
    // Fixed-format summary avoids allocating a JSON document on every periodic sample.
    PRAKIVA_LOGD("DIAGNOSTICS", "uptime_ms=%llu heap_free=%u heap_min=%u heap_largest=%u psram_free=%u loop_stack_min=%u control_max_us=%llu loop_max_us=%llu",
        (unsigned long long)now, unsigned(heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)),
        unsigned(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)),
        unsigned(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)),
        unsigned(heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)),
        unsigned(uxTaskGetStackHighWaterMark(nullptr)), (unsigned long long)control.maximum, (unsigned long long)loop.maximum);
    resourceManager.printDiagnostics();
#endif
}
}
