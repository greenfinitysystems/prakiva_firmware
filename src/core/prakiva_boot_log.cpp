#include "core/prakiva_psram_allocator.h"
#include "core/prakiva_boot_log.h"
#include "core/prakiva_storage.h"
#include "core/prakiva_time.h"
#include <LittleFS.h>
#include <esp_system.h>
#include <cstring>
namespace prakiva {
namespace {
constexpr char PATH[] = "/last_boot.json";
constexpr char TMP[] = "/last_boot.tmp";
constexpr size_t MAX_ENTRIES = 32;
JsonDocument record{psramJsonAllocator()};
bool ready = false;
bool hasWarnings = false;
bool hasFailures = false;
const char *resetReasonName(esp_reset_reason_t reason) {
    switch (reason) {
    case ESP_RST_POWERON: return "power_on";
    case ESP_RST_EXT: return "external";
    case ESP_RST_SW: return "software";
    case ESP_RST_PANIC: return "panic";
    case ESP_RST_INT_WDT: return "interrupt_watchdog";
    case ESP_RST_TASK_WDT: return "task_watchdog";
    case ESP_RST_WDT: return "watchdog";
    case ESP_RST_DEEPSLEEP: return "deep_sleep";
    case ESP_RST_BROWNOUT: return "brownout";
    case ESP_RST_SDIO: return "sdio";
    default: return "unknown";
    }
}
bool persist() {
    if (!ready || record.overflowed()) return false;
    File f = LittleFS.open(TMP, "w");
    if (!f) return false;
    const size_t written = serializeJson(record, f);
    f.flush(); f.close();
    if (!written) { LittleFS.remove(TMP); return false; }
    if (!LittleFS.rename(TMP, PATH)) { LittleFS.remove(TMP); return false; }
    return true;
}
void append(const char *level, const char *stage, const String &message) {
    if (!ready) return;
    JsonArray entries = record["entries"].as<JsonArray>();
    if (entries.size() >= MAX_ENTRIES) {
        entries.remove(0);
        record["truncated"] = true;
    }
    JsonObject entry = entries.add<JsonObject>();
    entry["elapsed_ms"] = millis() - record["start_ms"].as<uint32_t>();
    entry["level"] = level;
    entry["stage"] = stage;
    entry["message"] = message.substring(0, 160);
    if (!strcmp(level, "warning")) hasWarnings = true;
    if (!strcmp(level, "error")) hasFailures = true;
    record["outcome"] = hasFailures ? "failed" : (hasWarnings ? "warning" : "in_progress");
    persist();
}
}
bool beginBootLog() {
    if (!isStorageReady()) return false;
    ready = true;
    hasWarnings = false;
    hasFailures = false;
    record.clear();
    record["schema_version"] = 1;
    record["start_ms"] = millis();
    const esp_reset_reason_t reason = esp_reset_reason();
    record["reset_reason"] = resetReasonName(reason);
    record["reset_reason_code"] = static_cast<int>(reason);
    record["outcome"] = "in_progress";
    record["completed"] = false;
    record["truncated"] = false;
    record["entries"].to<JsonArray>();
    append("info", "storage", "LittleFS mounted; boot recording started");
    if (record.overflowed()) { ready = false; return false; }
    return LittleFS.exists(PATH);
}
void bootLogInfo(const char *stage, const String &message) { append("info", stage, message); }
void bootLogWarning(const char *stage, const String &message) { append("warning", stage, message); }
void bootLogFailure(const char *stage, const String &message) { append("error", stage, message); }
void finishBootLog() {
    uint32_t unixNow = 0;
    if (getCurrentUnixTime(unixNow) && unixNow >= 1704067200UL) {
        const uint32_t secondsSinceStart = (millis() - record["start_ms"].as<uint32_t>()) / 1000UL;
        record["boot_timestamp"] = unixNow > secondsSinceStart ? unixNow - secondsSinceStart : 0;
    }
    if (!ready) return;
    record["completed"] = true;
    record["elapsed_ms"] = millis() - record["start_ms"].as<uint32_t>();
    record["outcome"] = hasFailures ? "failed" : (hasWarnings ? "warning" : "completed");
    append("info", "startup", "Initialization sequence finished");
    record["outcome"] = hasFailures ? "failed" : (hasWarnings ? "warning" : "completed");
    persist();
}
void addLastBootLog(JsonObject data) {
    data["available"] = isStorageReady() && LittleFS.exists(PATH);
    if (!data["available"].as<bool>()) return;
    File f = LittleFS.open(PATH, "r");
    if (!f) { data["available"] = false; return; }
    JsonDocument saved{psramJsonAllocator()};
    const auto err = deserializeJson(saved, f);
    f.close();
    if (err || !saved["entries"].is<JsonArray>()) { data["available"] = false; data["error"] = "BOOT_LOG_INVALID"; return; }
    // If the clock was synchronized after boot completion, recover the current
    // boot timestamp from the monotonic uptime without changing the saved log.
    if (!saved["boot_timestamp"].is<uint32_t>()) {
        uint32_t unixNow = 0;
        if (getCurrentUnixTime(unixNow) && unixNow >= 1704067200UL) {
            const uint32_t elapsed = (millis() - saved["start_ms"].as<uint32_t>()) / 1000UL;
            if (unixNow > elapsed) saved["boot_timestamp"] = unixNow - elapsed;
        }
    }
    data["boot_log"] = saved.as<JsonVariantConst>();
}
}
