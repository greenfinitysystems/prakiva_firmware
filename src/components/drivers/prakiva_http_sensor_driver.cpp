#include "components/drivers/prakiva_http_sensor_driver.h"
#include "core/prakiva_time.h"
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <cmath>

namespace prakiva {
HttpSensorDriver::~HttpSensorDriver() {
    if (_task) { vTaskDelete(_task); _task = nullptr; }
    if (_mutex) { vSemaphoreDelete(_mutex); _mutex = nullptr; }
}

bool HttpSensorDriver::configure(const String &url, uint32_t intervalMs) {
    if (_status != ComponentStatus::NotInitialized ||
        !url.startsWith("http://") || url.length() > 256 ||
        intervalMs < 1000 || intervalMs > 3600000) return false;
    _url = url; _intervalMs = intervalMs;
    return true;
}

bool HttpSensorDriver::validateParameters(JsonObjectConst p) const {
    if (p.size() != 3 || !p["a"].is<double>() || !p["b"].is<double>() ||
        !p["endpoint_uri"].is<const char *>()) return false;
    const String uri = p["endpoint_uri"].as<String>();
    if (!uri.startsWith("http://") || uri.length() > 256 || uri.length() <= 7) return false;
    return std::isfinite(p["a"].as<double>()) && std::isfinite(p["b"].as<double>());
}

bool HttpSensorDriver::applyParameters(JsonObjectConst p) {
    if (!validateParameters(p)) return false;
    const double a = p["a"].as<double>();
    const double b = p["b"].as<double>();
    const String uri = p["endpoint_uri"].as<String>();
    if (_mutex) {
        if (xSemaphoreTake(_mutex, pdMS_TO_TICKS(100)) != pdTRUE) return false;
        _a = a; _b = b; _url = uri;
        xSemaphoreGive(_mutex);
    } else {
        _a = a; _b = b; _url = uri;
    }
    return true;
}

bool HttpSensorDriver::begin() {
    if (_url.isEmpty()) { _status = ComponentStatus::Error; return false; }
    _mutex = xSemaphoreCreateMutex();
    if (!_mutex) { _status = ComponentStatus::Error; return false; }
    _status = ComponentStatus::Ready;
    if (xTaskCreatePinnedToCore(taskEntry, "http_sensor", 8192, this, 1, &_task, 1) != pdPASS) {
        _status = ComponentStatus::Error;
        return false;
    }
    return true;
}

bool HttpSensorDriver::get(SensorValue &reading) {
    if (_status != ComponentStatus::Ready || !_mutex) return false;
    if (xSemaphoreTake(_mutex, pdMS_TO_TICKS(20)) != pdTRUE) return false;
    reading = _latest;
    xSemaphoreGive(_mutex);
    return true;
}

void HttpSensorDriver::taskEntry(void *argument) {
    static_cast<HttpSensorDriver *>(argument)->run();
}

void HttpSensorDriver::run() {
    for (;;) {
        SensorValue next;
        next.status = MeasurementStatus::SensorDisconnected;
        String url;
        double a = 0, b = 0;
        if (xSemaphoreTake(_mutex, portMAX_DELAY) == pdTRUE) {
            url = _url; a = _a; b = _b;
            xSemaphoreGive(_mutex);
        }
        if (WiFi.status() == WL_CONNECTED) {
            HTTPClient http;
            http.setTimeout(2000);
            if (http.begin(url)) {
                http.addHeader("Content-Type", "application/json");
                JsonDocument request;
                request["a"] = a;
                request["b"] = b;
                String body;
                serializeJson(request, body);
                int code = http.POST(body);
                if (code == HTTP_CODE_OK) {
                    JsonDocument response;
                    const String payload = http.getString();
                    if (payload.length() <= 1024 && !deserializeJson(response, payload) &&
                        String(response["status"] | "") == "ok" &&
                        response["value"].is<double>()) {
                        const double result = response["value"].as<double>();
                        if (std::isfinite(result)) {
                            next.value.numericValue = String(result, 3);
                            next.value.valueType = ValueType::Float64;
                            next.unit = _unit;
                            uint32_t now = 0;
                            next.timestamp = getCurrentUnixTime(now) ? now : 0;
                            next.valid = true;
                            next.status = MeasurementStatus::Ok;
                        }
                    }
                }
                if (!next.valid) next.status = code < 0 ? MeasurementStatus::SensorDisconnected : MeasurementStatus::Error;
                http.end();
            }
        }
        if (xSemaphoreTake(_mutex, portMAX_DELAY) == pdTRUE) {
            _latest = next;
            xSemaphoreGive(_mutex);
        }
        // Serial.printf("[HTTP SENSOR] %s value=%s status=%s\n", url.c_str(),
        //               next.valid ? next.value.numericValue.c_str() : "--",
        //               measurementStatusName(next.status));
        vTaskDelay(pdMS_TO_TICKS(_intervalMs));
    }
}
}
