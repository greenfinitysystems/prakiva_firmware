#include "components/drivers/prakiva_dormant_virtual_sensor_driver.h"
#include "core/prakiva_time.h"
#include "core/prakiva_alerts.h"
#include "core/prakiva_cycle_settings.h"
#include <ArduinoJson.h>
#include "components/core/prakiva_remote_http_transport.h"
#include <WiFi.h>
#include <cmath>

namespace prakiva
{
    DormantVirtualSensorDriver::~DormantVirtualSensorDriver()
    {
        if (_task)
            vTaskDelete(_task);
        if (_mutex)
            vSemaphoreDelete(_mutex);
    }
    bool DormantVirtualSensorDriver::setSelectedProtocol(const String &protocol)
    {
        if (protocol.length() && protocol != "http-get" && protocol != "http-post")
            return false;
        if (_mutex && xSemaphoreTake(_mutex, pdMS_TO_TICKS(100)) != pdTRUE)
            return false;
        _selectedProtocol = protocol;
        _latest = SensorValue{};
        ++_configGeneration;
        if (_mutex)
            xSemaphoreGive(_mutex);
        return true;
    }
    bool DormantVirtualSensorDriver::validateParameters(JsonObjectConst p) const
    {
        if (p.size() != 1 || !p["endpoint_uri"].is<const char *>())
            return false;
        String url = p["endpoint_uri"].as<String>();
        return url.isEmpty() || (url.startsWith("http://") && url.length() > 7 && url.length() <= 256);
    }
    bool DormantVirtualSensorDriver::applyParameters(JsonObjectConst p)
    {
        if (!validateParameters(p))
            return false;
        if (_mutex && xSemaphoreTake(_mutex, pdMS_TO_TICKS(100)) != pdTRUE)
            return false;
        _endpointUri = p["endpoint_uri"].as<String>();
        _latest = SensorValue{};
        ++_configGeneration;
        if (_mutex)
            xSemaphoreGive(_mutex);
        return startWorkerIfNeeded();
    }
    bool DormantVirtualSensorDriver::validateRequest(JsonObjectConst request) const
    {
        if (request.isNull())
            return true;
        for (JsonPairConst entry : request)
        {
            String key = entry.key().c_str();
            if (key != "include_controller_time" && key != "additional_json" && key != "sensor_mappings")
                return false;
        }
        JsonVariantConst time = request["include_controller_time"];
        if (!time.isUnbound() && !time.is<bool>())
            return false;
        JsonVariantConst extra = request["additional_json"];
        if (!extra.isUnbound() && !extra.is<JsonObjectConst>())
            return false;
        if (extra.is<JsonObjectConst>())
        {
            JsonObjectConst fields = extra.as<JsonObjectConst>();
            for (JsonPairConst entry : fields)
            {
                String key = entry.key().c_str();
                if (key.isEmpty() || key == "controller_time" || entry.value().is<JsonArrayConst>() ||
                    entry.value().is<JsonObjectConst>() || entry.value().isNull())
                    return false;
            }
        }
        JsonVariantConst mappings = request["sensor_mappings"];
        if (!mappings.isUnbound() && !mappings.is<JsonArrayConst>())
            return false;
        if (mappings.is<JsonArrayConst>())
        {
            JsonArrayConst arr = mappings.as<JsonArrayConst>();
            if (arr.size() > 12)
                return false;
            for (JsonVariantConst item : arr)
            {
                if (!item.is<JsonObjectConst>())
                    return false;
                JsonObjectConst map = item.as<JsonObjectConst>();
                if (!map["component_id"].is<const char *>() || !map["field"].is<const char *>())
                    return false;
                String id = map["component_id"].as<String>();
                String field = map["field"].as<String>();
                const bool included = map["include"].isUnbound() || map["include"].as<bool>();
                if (id.isEmpty() || id.length() > 80 || field.length() > 80 ||
                    (included && (field.isEmpty() || field == "controller_time")))
                    return false;
                if (!map["include"].isUnbound() && !map["include"].is<bool>())
                    return false;
                if (_registry && !_registry->find(id.c_str()))
                    return false;
                if (extra.is<JsonObjectConst>() && !extra.as<JsonObjectConst>()[field].isUnbound())
                    return false;
            }
        }
        JsonDocument doc;
        doc.set(request);
        return measureJson(doc) <= 2048;
    }
    bool DormantVirtualSensorDriver::applyRequest(JsonObjectConst request)
    {
        if (!validateRequest(request))
            return false;
        String encoded;
        if (request.isNull())
            encoded = "{}";
        else
            serializeJson(request, encoded);
        if (_mutex && xSemaphoreTake(_mutex, pdMS_TO_TICKS(100)) != pdTRUE)
            return false;
        _requestJson = encoded;
        _latest = SensorValue{};
        ++_configGeneration;
        if (_mutex)
            xSemaphoreGive(_mutex);
        return true;
    }
    bool DormantVirtualSensorDriver::startWorkerIfNeeded()
    {
        // Called after the protocol, request and endpoint have been applied.
        // Existing workers observe changes at the next polling cycle.
        if (!_begun || _task || _selectedProtocol.isEmpty() || _endpointUri.isEmpty())
            return true;
        if (xTaskCreatePinnedToCore(taskEntry, "remote_sensor", 8192, this, 1, &_task, 1) != pdPASS)
        {
            _status = ComponentStatus::Error;
            return false;
        }
        return true;
    }
    bool DormantVirtualSensorDriver::begin()
    {
        if (!_mutex)
            _mutex = xSemaphoreCreateMutex();
        if (!_mutex)
        {
            _status = ComponentStatus::Error;
            return false;
        }
        _begun = true;
        _status = ComponentStatus::Ready;
        return startWorkerIfNeeded();
    }
    bool DormantVirtualSensorDriver::get(SensorValue &reading)
    {
        if (_mutex)
        {
            if (xSemaphoreTake(_mutex, pdMS_TO_TICKS(20)) != pdTRUE)
                return false;
            reading = _latest;
            xSemaphoreGive(_mutex);
        }
        else
            reading = SensorValue{};
        return true;
    }
    void DormantVirtualSensorDriver::taskEntry(void *context)
    {
        static_cast<DormantVirtualSensorDriver *>(context)->run();
    }
    void DormantVirtualSensorDriver::run()
    {
        uint32_t observedGeneration = UINT32_MAX;
        for (;;)
        {
            String protocol, url, unit, requestConfig;
            uint32_t generation = 0;
            if (xSemaphoreTake(_mutex, portMAX_DELAY) == pdTRUE)
            {
                protocol = _selectedProtocol;
                url = _endpointUri;
                unit = _unit;
                requestConfig = _requestJson;
                generation = _configGeneration;
                xSemaphoreGive(_mutex);
            }
            if (generation != observedGeneration)
            {
                _httpFaultActive = false;
                _consecutiveHttpFailures = 0;
                observedGeneration = generation;
            }
            bool dependencyUnavailable = false;
            SensorValue next;
            next.status = MeasurementStatus::Invalid;
            if (!protocol.isEmpty() && !url.isEmpty())
            {
                next.status = MeasurementStatus::SensorDisconnected;
                if (WiFi.status() == WL_CONNECTED)
                {
                    uint32_t now = 0;
                    const bool timeValid = getCurrentUnixTime(now);
                    const RemoteHttpResult transport = executeRemoteHttpRequest(
                        protocol, url, requestConfig, _registry, timeValid, now);
                    dependencyUnavailable = transport.dependencyUnavailable;
                    if (transport.httpCode == 200)
                    {
                        JsonDocument response;
                        if (transport.responseBody.length() <= 1024 &&
                            !deserializeJson(response, transport.responseBody) &&
                            String(response["status"] | "") == "ok" && response["value"].is<double>())
                        {
                            const double value = response["value"].as<double>();
                            if (std::isfinite(value))
                            {
                                next.value.numericValue = String(value, 3);
                                next.value.valueType = ValueType::Float64;
                                next.unit = unit;
                                next.timestamp = timeValid ? now : 0;
                                next.valid = true;
                                next.status = MeasurementStatus::Ok;
                            }
                        }
                    }
                    if (!next.valid)
                    {
                        Serial.printf("[REMOTE_SENSOR] Invalid measurement: HTTP=%d started=%d response_bytes=%u\n",
                                      transport.httpCode, transport.requestStarted,
                                      static_cast<unsigned>(transport.responseBody.length()));
                        next.status = dependencyUnavailable ? MeasurementStatus::Invalid :
                            (transport.httpCode < 0 ? MeasurementStatus::SensorDisconnected : MeasurementStatus::Error);
                    }
                }
            }
            bool published = false;
            if (xSemaphoreTake(_mutex, portMAX_DELAY) == pdTRUE)
            {
                if (generation == _configGeneration)
                {
                    _latest = next;
                    published = true;
                }
                xSemaphoreGive(_mutex);
            }
            if (!published || protocol.isEmpty() || url.isEmpty())
            {
                vTaskDelay(pdMS_TO_TICKS(500));
                continue;
            }
            // The published sensor reading is authoritative. Report one event
            // per failure/recovery transition, not one per polling iteration.
            bool reportFailure = false;
            bool reportRecovery = false;
            if (dependencyUnavailable)
            {
                _consecutiveHttpFailures = 0;
            }
            else if (next.valid)
            {
                reportRecovery = _httpFaultActive;
                _httpFaultActive = false;
                _consecutiveHttpFailures = 0;
            }
            else if (!_httpFaultActive)
            {
                if (_consecutiveHttpFailures < 3) ++_consecutiveHttpFailures;
                if (_consecutiveHttpFailures == 3)
                {
                    _httpFaultActive = true;
                    reportFailure = true;
                }
            }
            if (reportFailure || reportRecovery)
            {
                String source = url.substring(0, url.indexOf('?') < 0 ? url.length() : url.indexOf('?'));
                const int scheme = source.indexOf("://");
                if (scheme >= 0)
                {
                    const int at = source.indexOf('@', scheme + 3);
                    const int slash = source.indexOf('/', scheme + 3);
                    if (at >= 0 && (slash < 0 || at < slash))
                        source = source.substring(0, scheme + 3) + source.substring(at + 1);
                }
                if (reportRecovery)
                    queueAlert("HTTP_SENSOR_RECOVERED", source, "Remote sensor response recovered");
                else
                    queueAlert("HTTP_SENSOR_FAILED", source, "Three consecutive remote sensor HTTP requests or responses failed");
            }
            vTaskDelay(pdMS_TO_TICKS(remoteSensorIntervalSeconds() * 1000UL));
        }
    }
} // namespace prakiva
