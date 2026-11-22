#include "core/prakiva_alerts.h"
#include "core/prakiva_storage.h"
#include <LittleFS.h>
#include <time.h>
namespace prakiva {
namespace {
constexpr char PATH[] = "/alerts.json";
constexpr char TMP[] = "/alerts.tmp";
constexpr size_t MAX_ALERTS = 100;
JsonDocument mailbox;
bool ready = false;
uint32_t nextId = 1;
uint32_t dropped = 0;
bool persist() {
    if (!ready) return false;
    JsonDocument doc;
    doc["next_id"] = nextId;
    doc["dropped"] = dropped;
    doc["alerts"] = mailbox["alerts"];
    File f = LittleFS.open(TMP, "w");
    if (!f) return false;
    const size_t written = serializeJson(doc, f);
    f.flush(); f.close();
    if (!written) { LittleFS.remove(TMP); return false; }
    // LittleFS rename replaces the destination atomically on ESP32.
    if (!LittleFS.rename(TMP, PATH)) { LittleFS.remove(TMP); return false; }
    return true;
}
}
bool beginAlerts() {
    if (!isStorageReady()) return false;
    mailbox.clear();
    mailbox["alerts"].to<JsonArray>();
    nextId = 1; dropped = 0;
    if (LittleFS.exists(PATH)) {
        File f = LittleFS.open(PATH, "r");
        JsonDocument doc;
        const auto err = deserializeJson(doc, f);
        f.close();
        if (err || !doc["alerts"].is<JsonArray>()) {
            Serial.println("[ALERTS] Invalid mailbox; preserving file, service unavailable");
            return false;
        }
        mailbox["alerts"] = doc["alerts"];
        nextId = doc["next_id"] | 1U;
        dropped = doc["dropped"] | 0U;
        uint32_t maxId = 0;
        for (JsonObjectConst a : mailbox["alerts"].as<JsonArrayConst>()) {
            const uint32_t id = a["id"] | 0U;
            if (id > maxId) maxId = id;
        }
        if (nextId <= maxId) nextId = maxId + 1;
    }
    ready = true;
    return true;
}
bool queueAlert(const char *code, const String &source, const String &message) {
    if (!ready || !code || !*code || nextId == 0 || nextId == UINT32_MAX) return false;
    // Prepare a copy; do not modify the in-memory queue if persistence fails.
    JsonDocument old;
    old.set(mailbox);
    const uint32_t oldNext = nextId, oldDropped = dropped;
    JsonArray a = mailbox["alerts"].as<JsonArray>();
    if (a.size() >= MAX_ALERTS) { a.remove(0); ++dropped; }
    JsonObject item = a.add<JsonObject>();
    item["id"] = nextId++;
    item["timestamp"] = static_cast<uint32_t>(time(nullptr));
    item["code"] = code;
    item["source"] = source.substring(0, 96);
    item["message"] = message.substring(0, 192);
    if (persist()) return true;
    mailbox.set(old); nextId = oldNext; dropped = oldDropped;
    return false;
}
void addQueuedAlerts(JsonObject data) {
    data["alerts"] = mailbox["alerts"];
    data["dropped_total"] = dropped;
    data["last_id"] = nextId - 1;
    data["available"] = ready;
}
bool acknowledgeAlerts(uint32_t throughId, uint32_t &removed) {
    removed = 0;
    if (!ready) return false;
    if (throughId >= nextId) return false;
    JsonDocument old; old.set(mailbox);
    JsonArray a = mailbox["alerts"].as<JsonArray>();
    for (size_t i = 0; i < a.size();) {
        if ((a[i]["id"] | 0U) <= throughId) { a.remove(i); ++removed; }
        else ++i;
    }
    if (removed == 0) return true;
    if (persist()) return true;
    mailbox.set(old); removed = 0;
    return false;
}
}
