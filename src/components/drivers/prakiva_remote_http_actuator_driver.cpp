#include "components/drivers/prakiva_remote_http_actuator_driver.h"
#include "components/core/prakiva_remote_http_transport.h"
#include "core/prakiva_time.h"
#include <WiFi.h>
#include <ArduinoJson.h>
#include <cmath>
#include <cstdlib>

namespace prakiva {
RemoteHttpActuatorDriver::~RemoteHttpActuatorDriver() {
    if (_task) vTaskDelete(_task);
    if (_mutex) vSemaphoreDelete(_mutex);
}
bool RemoteHttpActuatorDriver::begin() {
    if (!_mutex) _mutex = xSemaphoreCreateMutex();
    if (!_mutex) { _status = ComponentStatus::Error; return false; }
    if (!_task && xTaskCreatePinnedToCore(taskEntry, "remote_act", 8192, this, 1, &_task, 1) != pdPASS) {
        _status = ComponentStatus::Error;
        return false;
    }
    _status = ComponentStatus::Ready;
    return true;
}
bool RemoteHttpActuatorDriver::configure(const String &protocol, const String &endpoint,
    const String &requestJson, const String &commandField, ComponentRegistry *registry) {
    if (protocol != "http-get" && protocol != "http-post" && !protocol.isEmpty()) return false;
    if (!endpoint.isEmpty() && (!endpoint.startsWith("http://") || endpoint.length() > 256)) return false;
    if (commandField.isEmpty() || commandField.length() > 80 || commandField == "controller_time") return false;
    JsonDocument doc;
    if (deserializeJson(doc, requestJson) || !doc.is<JsonObject>()) return false;
    if (!_mutex) _mutex = xSemaphoreCreateMutex();
    if (!_mutex || xSemaphoreTake(_mutex, pdMS_TO_TICKS(100)) != pdTRUE) return false;
    // Reject configuration changes during an in-flight or queued request.
    if (_busy || _pendingReady) { xSemaphoreGive(_mutex); return false; }
    _protocol = protocol; _endpoint = endpoint; _requestJson = requestJson;
    _commandField = commandField; _registry = registry;
    xSemaphoreGive(_mutex);
    return true;
}
bool RemoteHttpActuatorDriver::get(NumericValue &value) {
    if (!_mutex || xSemaphoreTake(_mutex, pdMS_TO_TICKS(20)) != pdTRUE) return false;
    bool available = _hasAccepted;
    if (available) value = _lastAccepted;
    xSemaphoreGive(_mutex);
    return available;
}
bool RemoteHttpActuatorDriver::set(const NumericValue &value) {
    if (_status != ComponentStatus::Ready || !value.isValid()) return false;
    char *end = nullptr;
    double number = strtod(value.numericValue.c_str(), &end);
    if (end == value.numericValue.c_str() || *end != '\0' || !std::isfinite(number)) return false;
    if (xSemaphoreTake(_mutex, pdMS_TO_TICKS(20)) != pdTRUE) return false;
    if (_protocol.isEmpty() || _endpoint.isEmpty() || _busy || _pendingReady) {
        xSemaphoreGive(_mutex); return false;
    }
    _pending = value;
    _pendingReady = true;
    _completed = false;
    xSemaphoreGive(_mutex);
    xTaskNotifyGive(_task);
    return true; // Accepted for dispatch, NOT HTTP completion.
}
bool RemoteHttpActuatorDriver::lastRequestCompleted(bool &succeeded, int &httpCode) {
    if (!_mutex || xSemaphoreTake(_mutex, pdMS_TO_TICKS(20)) != pdTRUE) return false;
    bool completed = _completed;
    succeeded = _succeeded;
    httpCode = _httpCode;
    xSemaphoreGive(_mutex);
    return completed;
}
void RemoteHttpActuatorDriver::taskEntry(void *context) {
    static_cast<RemoteHttpActuatorDriver *>(context)->run();
}
void RemoteHttpActuatorDriver::run() {
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        NumericValue command;
        String protocol, endpoint, request, field;
        ComponentRegistry *registry = nullptr;
        if (xSemaphoreTake(_mutex, portMAX_DELAY) != pdTRUE) continue;
        if (!_pendingReady) { xSemaphoreGive(_mutex); continue; }
        command = _pending; _pendingReady = false; _busy = true;
        protocol = _protocol; endpoint = _endpoint; request = _requestJson;
        field = _commandField; registry = _registry;
        xSemaphoreGive(_mutex);
        double numeric = strtod(command.numericValue.c_str(), nullptr);
        int code = -1;
        if (WiFi.status() == WL_CONNECTED) {
            uint32_t now = 0;
            bool valid = getCurrentUnixTime(now);
            const RemoteHttpResult result = executeRemoteHttpRequest(
                protocol, endpoint, request, registry, valid, now, field.c_str(), &numeric);
            code = result.httpCode;
        }
        if (xSemaphoreTake(_mutex, portMAX_DELAY) == pdTRUE) {
            _httpCode = code; _succeeded = code == 200; _completed = true;
            if (_succeeded) { _lastAccepted = command; _hasAccepted = true; }
            _busy = false;
            xSemaphoreGive(_mutex);
        }
    }
}
} // namespace prakiva
