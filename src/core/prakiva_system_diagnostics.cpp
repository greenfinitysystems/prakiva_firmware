#include "core/prakiva_system_diagnostics.h"
#include "product/prakiva_resource_manager.h"
#include <Arduino.h>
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
TaskHandle_t loopTask = nullptr;
esp_reset_reason_t reason = ESP_RST_UNKNOWN;
uint64_t lastPrint = 0;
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
}
void beginSystemDiagnostics() {
    reason = esp_reset_reason(); loopTask = xTaskGetCurrentTaskHandle();
    Serial.printf("[DIAGNOSTICS] Reset reason: %s (%d)\n", resetName(), int(reason));
}
void recordControlDuration(uint64_t us) { control.record(us); }
void recordLoopDuration(uint64_t us) { loop.record(us); }
void appendSystemDiagnostics(JsonObject o) {
    o["uptime_ms"] = uint64_t(esp_timer_get_time()) / 1000;
    o["reset_reason"] = resetName(); o["reset_reason_code"] = int(reason);
    memory(o["internal_heap"].to<JsonObject>(), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    memory(o["psram"].to<JsonObject>(), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    control.append(o["control_processing"].to<JsonObject>());
    loop.append(o["main_loop"].to<JsonObject>());
    if (loopTask) o["loop_stack_min_free_bytes"] = uxTaskGetStackHighWaterMark(loopTask);
    else o["loop_stack_min_free_bytes"] = nullptr;
    resourceManager.appendDiagnostics(o["resources"].to<JsonArray>());
}
void printSystemDiagnosticsPeriodically() {
    const uint64_t now = uint64_t(esp_timer_get_time()) / 1000;
    if (now - lastPrint < 30000) return;
    lastPrint = now;
    // Fixed-format summary avoids allocating a JSON document on every periodic sample.
    Serial.printf("[DIAGNOSTICS] uptime_ms=%llu heap_free=%u heap_min=%u heap_largest=%u psram_free=%u loop_stack_min=%u control_max_us=%llu loop_max_us=%llu\n",
        (unsigned long long)now, unsigned(heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)),
        unsigned(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)),
        unsigned(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)),
        unsigned(heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)),
        unsigned(uxTaskGetStackHighWaterMark(nullptr)), (unsigned long long)control.maximum, (unsigned long long)loop.maximum);
    resourceManager.printDiagnostics();
}
}
