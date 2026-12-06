#include "core/prakiva_psram_allocator.h"
#include "product/prakiva_resource_manager.h"
#include "core/prakiva_cycle_settings.h"
#include "core/prakiva_time.h"
#include "core/prakiva_ota.h"
#include "core/prakiva_alerts.h"
#include "components/core/prakiva_remote_http_transport.h"
#include <WiFi.h>
#include <cmath>
#include <cstring>

namespace prakiva {
ResourceManager resourceManager;

bool ResourceManager::begin(const ResourceRegistry &registry) {
    if (_ready) return true; // Boot-only lifecycle.
    _count = 0;
    for (size_t i = registry.productCount(); i < registry.instanceCount(); ++i) {
        JsonObjectConst declaration = registry.at(i);
        const char *id = declaration["id"] | "";
        const char *direction = declaration["direction"] | "";
        if (!id[0] || _count >= MAX_RESOURCE_INSTANCES ||
            (strcmp(direction, "in") != 0 && strcmp(direction, "out") != 0)) {
            _count = 0;
            return false;
        }
        Entry &entry = _entries[_count++];
        entry.id = id;
        entry.declaration = declaration;
        entry.direction = strcmp(direction, "in") == 0 ? Direction::In : Direction::Out;
    }
    // A slow endpoint must not delay another endpoint or the controller loop.
    for (size_t i = 0; i < _count; ++i) {
        Entry &e = _entries[i];
        e.mutex = xSemaphoreCreateMutex();
        if (!e.mutex || xTaskCreatePinnedToCore(taskEntry, e.direction == Direction::In ? "resource_in" : "resource_out", 8192, &e, 1, &e.task, 1) != pdPASS) {
            if (e.mutex) { vSemaphoreDelete(e.mutex); e.mutex = nullptr; }
            e.state = "WORKER_ERROR";
            Serial.printf("[RESOURCE MANAGER] Worker creation failed: %s\n", e.id);
        }
    }
    _ready = true;
    Serial.printf("[RESOURCE MANAGER] Ready: endpoints=%u IN execution=enabled OUT execution=enabled\n", static_cast<unsigned>(_count));
    return true;
}

void ResourceManager::taskEntry(void *context) {
    Entry &e = *static_cast<Entry *>(context);
    if (e.direction == Direction::In) run(e); else runOut(e);
}

// One outstanding command per resource; never silently replace or retry it.
const char *ResourceManager::submitCommand(const char *id, JsonVariantConst value, uint32_t &sequence) {
    if (!_ready) return "RESOURCE_NOT_READY";
    if (otaActivationPending() || otaTrialPending()) return "OTA_BUSY";
    for (size_t i = 0; i < _count; ++i) {
        Entry &e = _entries[i];
        if (strcmp(e.id, id)) continue;
        if (e.direction != Direction::Out) return "RESOURCE_DIRECTION_INVALID";
        if (!e.task || !e.mutex) return "RESOURCE_NOT_READY";
        const char *field = e.declaration["command_field"] | "";
        if (*field ? (value.is<bool>() || !value.is<double>() || !std::isfinite(value.as<double>())) : !value.isUnbound())
            return "INVALID_REQUEST";
        if (xSemaphoreTake(e.mutex, 0) != pdTRUE) return "RESOURCE_BUSY";
        if (e.busy) { xSemaphoreGive(e.mutex); return "RESOURCE_BUSY"; }
        e.command = *field ? value.as<double>() : 0;
        sequence = ++e.sequence;
        e.busy = true;
        e.commandStatus = "QUEUED";
        e.state = "QUEUED";
        xSemaphoreGive(e.mutex);
        xTaskNotifyGive(e.task);
        return nullptr;
    }
    return "RESOURCE_NOT_FOUND";
}

// Alert ownership follows the transport, not the number of bound components.
static void reportTransition(const char *id, bool input, bool ok, const char *state,
                             uint8_t &failures, bool &fault) {
    if (!strcmp(state,"DEPENDENCY_UNAVAILABLE") || !strcmp(state,"OTA_BUSY")) { failures=0; return; }
    if (ok) {
        if (fault) queueAlert(input ? "HTTP_SENSOR_RECOVERED" : "HTTP_ACTUATOR_RECOVERED", id, "Resource communication recovered");
        fault=false; failures=0;
    } else if (!fault && ++failures>=3) {
        fault=true;
        queueAlert(input ? "HTTP_SENSOR_FAILED" : "HTTP_ACTUATOR_FAILED", id, "Three consecutive resource requests failed");
    }
}
void ResourceManager::runOut(Entry &e) {
    uint8_t failures=0; bool fault=false;
    const String protocol = e.declaration["protocol"].as<String>();
    const String url = e.declaration["endpoint_uri"].as<String>();
    const char *field = e.declaration["command_field"] | "";
    String request;
    if (e.declaration["request"].isNull()) request = "{}";
    else serializeJson(e.declaration["request"], request);
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        // Rate limit attempts, not callers. Recheck timing after each wait.
        while (e.attempted) {
            const uint32_t interval = remoteActuatorIntervalSeconds() * 1000UL;
            const uint32_t elapsed = millis() - e.lastAttempt;
            if (elapsed >= interval) break;
            vTaskDelay(pdMS_TO_TICKS(interval - elapsed) + 1);
        }
        xSemaphoreTake(e.mutex, portMAX_DELAY);
        const double command = e.command;
        e.state = e.commandStatus = "RUNNING";
        e.attempted = true;
        e.lastAttempt = millis();
        ++e.attempts;
        e.httpCode = -1;
        xSemaphoreGive(e.mutex);
        RemoteHttpResult result;
        const char *state = "OFFLINE";
        // A queued external command must not start during OTA activation/trial.
        if (otaActivationPending() || otaTrialPending()) state = "OTA_BUSY";
        else if (WiFi.status() == WL_CONNECTED) {
            uint32_t now = 0;
            const bool timeValid = getCurrentUnixTime(now);
            result = executeRemoteHttpRequest(protocol, url, request, timeValid, now, field, *field ? &command : nullptr);
            state = result.dependencyUnavailable ? "DEPENDENCY_UNAVAILABLE" : "HTTP_ERROR";
            if (result.httpCode == 200) state = "AVAILABLE";
        }
        const bool ok = result.httpCode == 200;
        xSemaphoreTake(e.mutex, portMAX_DELAY);
        e.state = state;
        ++(ok ? e.successes : e.failures);
        if (result.httpCode == -11) ++e.timeouts;
        e.lastDuration = millis() - e.lastAttempt;
        if (e.lastDuration > e.maxDuration) e.maxDuration = e.lastDuration;
        e.commandStatus = ok ? "SUCCEEDED" : "FAILED";
        e.httpCode = result.httpCode;
        if (ok) { e.succeeded = true; e.lastSuccess = millis(); }
        e.busy = false;
        xSemaphoreGive(e.mutex);
        reportTransition(e.id,false,ok,state,failures,fault);
        Serial.printf("[RESOURCE OUT] %s | %s | HTTP=%d\n", e.id, state, result.httpCode);
    }
}

void ResourceManager::run(Entry &e) {
    uint8_t failures=0; bool fault=false;
    const String protocol = e.declaration["protocol"].as<String>();
    const String url = e.declaration["endpoint_uri"].as<String>();
    String request;
    if (e.declaration["request"].isNull()) request = "{}";
    else serializeJson(e.declaration["request"], request);
    for (;;) {
        xSemaphoreTake(e.mutex, portMAX_DELAY);
        e.busy = true;
        e.attempted = true;
        e.lastAttempt = millis();
        ++e.attempts;
        xSemaphoreGive(e.mutex);
        RemoteHttpResult result;
        const char *state = "OFFLINE";
        JsonDocument next{prakiva::psramJsonAllocator()};
        bool valid = false;
        if (WiFi.status() == WL_CONNECTED) {
            uint32_t now = 0;
            const bool timeValid = getCurrentUnixTime(now);
            result = executeRemoteHttpRequest(protocol, url, request, timeValid, now);
            state = result.dependencyUnavailable ? "DEPENDENCY_UNAVAILABLE" : "HTTP_ERROR";
            if (result.httpCode == 200) {
                state = "INVALID_RESPONSE";
                JsonDocument response{prakiva::psramJsonAllocator()};
                if (result.responseBody.length() <= 4096 && !deserializeJson(response, result.responseBody) && response.is<JsonObject>()) {
                    // Existing endpoints use status=ok and top-level value; named outputs
                    // use the same top-level object. A declared status output is ordinary data.
                    JsonObjectConst returns = e.declaration["returns"].as<JsonObjectConst>();
                    valid = returns.size() > 0 && (!returns["status"].isUnbound() || response["status"].isUnbound() || response["status"] == "ok");
                    for (JsonPairConst output : returns) {
                        const char *name = output.key().c_str();
                        const char *type = output.value().as<const char *>();
                        JsonVariantConst v = response[name];
                        bool matches = false;
                        if (!strcmp(type, "float")) matches = !v.is<bool>() && v.is<double>() && std::isfinite(v.as<double>());
                        else if (!strcmp(type, "int")) matches = !v.is<bool>() && v.is<int64_t>();
                        else if (!strcmp(type, "bool")) matches = v.is<bool>();
                        else if (!strcmp(type, "string")) matches = v.is<const char *>();
                        if (!matches || !next[name].set(v)) { valid = false; break; }
                    }
                    if (next.overflowed()) valid = false;
                    if (valid) state = "AVAILABLE";
                }
            }
        }
        xSemaphoreTake(e.mutex, portMAX_DELAY);
        const bool changed = strcmp(e.state, state) != 0;
        e.state = state;
        e.httpCode = result.httpCode;
        e.busy = false;
        e.valid = valid;
        ++(valid ? e.successes : e.failures);
        if (result.httpCode == -11) ++e.timeouts;
        e.lastDuration = millis() - e.lastAttempt;
        if (e.lastDuration > e.maxDuration) e.maxDuration = e.lastDuration;
        if (valid) {
            e.values = std::move(next);
            if (!getCurrentUnixTime(e.sampleTime)) e.sampleTime = 0;
            e.lastSuccess = millis();
            e.succeeded = true;
        } else e.values.clear();
        xSemaphoreGive(e.mutex);
        reportTransition(e.id,true,valid,state,failures,fault);
        if (changed) Serial.printf("[RESOURCE IN] %s | %s | HTTP=%d\n", e.id, state, result.httpCode);
        // Same completion-to-next-attempt timing semantics as legacy remote sensors.
        vTaskDelay(pdMS_TO_TICKS(remoteSensorIntervalSeconds() * 1000UL));
    }
}

bool ResourceManager::outBusy() const {
    for (size_t i = 0; i < _count; ++i) {
        const Entry &e = _entries[i];
        if (e.direction != Direction::Out || !e.mutex) continue;
        if (xSemaphoreTake(e.mutex, 0) != pdTRUE) return true;
        const bool busy = e.busy;
        xSemaphoreGive(e.mutex);
        if (busy) return true;
    }
    return false;
}

bool ResourceManager::readNumeric(const char *id, const char *field, double &value, uint32_t &timestamp) const {
    if (!_ready || !id || !field) return false;
    for (size_t i=0;i<_count;++i) {
        const Entry &e=_entries[i];
        if (strcmp(e.id,id) || e.direction!=Direction::In || !e.mutex) continue;
        if (xSemaphoreTake(e.mutex,pdMS_TO_TICKS(20))!=pdTRUE) return false;
        JsonVariantConst v=e.values[field];
        bool ok=e.valid && (v.is<double>() || v.is<bool>());
        if (ok) { value=v.is<bool>() ? (v.as<bool>() ? 1.0 : 0.0) : v.as<double>(); timestamp=e.sampleTime; }
        xSemaphoreGive(e.mutex); return ok;
    }
    return false;
}
bool ResourceManager::commandCompleted(const char *id, uint32_t sequence, bool &success) const {
    if (!_ready || !id) return false;
    for (size_t i=0;i<_count;++i) {
        const Entry &e=_entries[i];
        if (strcmp(e.id,id) || e.direction!=Direction::Out || !e.mutex) continue;
        if (xSemaphoreTake(e.mutex,pdMS_TO_TICKS(20))!=pdTRUE) return false;
        bool done=e.sequence!=sequence || !e.busy;
        success=e.sequence==sequence && !strcmp(e.commandStatus,"SUCCEEDED");
        xSemaphoreGive(e.mutex); return done;
    }
    return false;
}

bool ResourceManager::copyValues(const char *id, JsonDocument &target, uint32_t *timestamp) const {
    if (!_ready || !id) return false;
    for (size_t i = 0; i < _count; ++i) {
        const Entry &e = _entries[i];
        if (strcmp(e.id, id) || !e.mutex) continue;
        if (xSemaphoreTake(e.mutex, 0) != pdTRUE) return false;
        const bool ok = e.valid && target.set(e.values.as<JsonVariantConst>());
        if(ok && timestamp) *timestamp=e.sampleTime;
        xSemaphoreGive(e.mutex);
        return ok;
    }
    return false;
}

bool ResourceManager::appendStatus(const char *id, JsonObject target) const {
    if (!_ready || !id) return false;
    for (size_t i = 0; i < _count; ++i) {
        const Entry &e = _entries[i];
        if (strcmp(e.id, id)) continue;
        const bool input = e.direction == Direction::In;
        const uint32_t interval = input ? remoteSensorIntervalSeconds() : remoteActuatorIntervalSeconds();
        if (e.mutex && xSemaphoreTake(e.mutex, pdMS_TO_TICKS(20)) != pdTRUE) return false;
        target["state"] = e.state;
        target["execution_enabled"] = e.task != nullptr;
        target["busy"] = e.busy;
        if (e.attempted) { target["last_attempt_ms"] = e.lastAttempt; target["last_http_code"] = e.httpCode; }
        else { target["last_attempt_ms"] = nullptr; target["last_http_code"] = nullptr; }
        if (e.succeeded) target["last_success_ms"] = e.lastSuccess;
        else target["last_success_ms"] = nullptr;
        target["interval_seconds"] = interval;
        if (input) {
            target["valid"] = e.valid;
            if (e.valid) target["values"].set(e.values.as<JsonVariantConst>());
            else target["values"] = nullptr;
        } else {
            target["command_status"] = e.commandStatus;
            target["command_sequence"] = e.sequence;
        }
        if (e.mutex) xSemaphoreGive(e.mutex);
        return true;
    }
    return false;
}

void ResourceManager::appendDiagnostics(JsonArray target) const {
    for (size_t i = 0; i < _count; ++i) {
        const Entry &e = _entries[i];
        JsonObject o = target.add<JsonObject>();
        o["id"] = e.id;
        if (!e.mutex || xSemaphoreTake(e.mutex, 0) != pdTRUE) { o["sample_available"] = false; continue; }
        const auto attempts = e.attempts, successes = e.successes, failures = e.failures, timeouts = e.timeouts;
        const auto last = e.lastDuration, maximum = e.maxDuration;
        xSemaphoreGive(e.mutex);
        o["sample_available"] = true;
        o["attempts"] = attempts; o["successes"] = successes; o["failures"] = failures; o["timeouts"] = timeouts;
        o["last_duration_ms"] = last; o["max_duration_ms"] = maximum;
        if (e.task) o["stack_min_free_bytes"] = uxTaskGetStackHighWaterMark(e.task);
        else o["stack_min_free_bytes"] = nullptr;
    }
}
void ResourceManager::printDiagnostics() const {
    for (size_t i = 0; i < _count; ++i) {
        const Entry &e = _entries[i];
        if (!e.mutex || xSemaphoreTake(e.mutex, 0) != pdTRUE) continue;
        const auto attempts = e.attempts, failures = e.failures, timeouts = e.timeouts;
        const auto maximum = e.maxDuration;
        xSemaphoreGive(e.mutex);
        Serial.printf("[DIAGNOSTICS RESOURCE] %s attempts=%llu failures=%llu timeouts=%llu max_ms=%u stack_min=%u\n",
            e.id, (unsigned long long)attempts, (unsigned long long)failures, (unsigned long long)timeouts,
            unsigned(maximum), e.task ? unsigned(uxTaskGetStackHighWaterMark(e.task)) : 0U);
    }
}
}
