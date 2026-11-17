#include "components/drivers/prakiva_dormant_virtual_sensor_driver.h"
#include "core/prakiva_time.h"
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <cmath>
#include <time.h>
#include <cstdlib>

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
                if (id.isEmpty() || field.isEmpty() || field == "controller_time" || id.length() > 80 || field.length() > 80)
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
    static String encodedQuery(const String &value)
    {
        const char *hex = "0123456789ABCDEF";
        String out;
        for (size_t i = 0; i < value.length(); ++i)
        {
            unsigned char c = static_cast<unsigned char>(value[i]);
            if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~')
                out += char(c);
            else
            {
                out += '%';
                out += hex[c >> 4];
                out += hex[c & 15];
            }
        }
        return out;
    }
    static String isoControllerTime(uint32_t utc)
    {
        const int offset = getScheduleOffsetMinutes();
        time_t local = static_cast<time_t>(utc) + static_cast<long>(offset) * 60;
        struct tm tmValue;
        gmtime_r(&local, &tmValue);
        char buffer[40];

        strftime(buffer, sizeof(buffer), "%Y-%m-%dT%H:%M:%S", &tmValue);

        String result(buffer);

        char offsetBuffer[8];
        snprintf(offsetBuffer, sizeof(offsetBuffer), "%c%02d:%02d",
                 offset < 0 ? '-' : '+',
                 abs(offset) / 60,
                 abs(offset) % 60);

        result += offsetBuffer;
        return result;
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
            SensorValue next;
            next.status = MeasurementStatus::Invalid;
            if (!protocol.isEmpty() && !url.isEmpty())
            {
                next.status = MeasurementStatus::SensorDisconnected;
                if (WiFi.status() == WL_CONNECTED)
                {
                    HTTPClient http;
                    http.setTimeout(2000);
                    uint32_t now = 0;
                    const bool timeValid = getCurrentUnixTime(now);
                    JsonDocument config;
                    deserializeJson(config, requestConfig);
                    JsonObjectConst requestSettings = config.as<JsonObjectConst>();
                    JsonDocument request;
                    JsonObject payload = request.to<JsonObject>();
                    JsonObjectConst extra = requestSettings["additional_json"].as<JsonObjectConst>();
                    for (JsonPairConst field : extra)
                        payload[field.key().c_str()].set(field.value());
                    JsonArrayConst mappings = requestSettings["sensor_mappings"].as<JsonArrayConst>();
                    for (JsonVariantConst item : mappings)
                    {
                        if (item["include"].is<bool>() && !item["include"].as<bool>())
                            continue;
                        const char *id = item["component_id"] | "";
                        const char *field = item["field"] | "";
                        IComponent *component = _registry ? _registry->find(id) : nullptr;
                        ISensorDriver *source = component ? component->asSensorDriver() : nullptr;
                        SensorValue reading;
                        if (source && source->get(reading) && reading.valid && reading.status == MeasurementStatus::Ok)
                        {
                            const double value = strtod(reading.value.numericValue.c_str(), nullptr);
                            if (std::isfinite(value))
                                payload[field] = value;
                        }
                    }
                    const bool includeTime = requestSettings["include_controller_time"].isUnbound() ||
                                             requestSettings["include_controller_time"].as<bool>();
                    if (timeValid && includeTime)
                        payload["controller_time"] = isoControllerTime(now);
                    int code = -1;
                    String target = url;
                    if (protocol == "http-get")
                    {
                        for (JsonPair field : payload)
                        {
                            String value;
                            serializeJson(field.value(), value);
                            if (field.value().is<const char *>())
                                value = field.value().as<String>();
                            target += (target.indexOf('?') >= 0 ? "&" : "?") +
                                      encodedQuery(field.key().c_str()) + "=" + encodedQuery(value);
                        }
                    }
                    if (target.length() <= 1800 && http.begin(target))
                    {
                        if (protocol == "http-get")
                            code = http.GET();
                        else if (protocol == "http-post")
                        {
                            http.addHeader("Content-Type", "application/json");
                            String body;
                            serializeJson(request, body);
                            code = http.POST(body);
                        }
                        if (code == HTTP_CODE_OK)
                        {
                            String payload = http.getString();
                            JsonDocument response;
                            if (payload.length() <= 1024 && !deserializeJson(response, payload) &&
                                String(response["status"] | "") == "ok" && response["value"].is<double>())
                            {
                                double value = response["value"].as<double>();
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
                            next.status = code < 0 ? MeasurementStatus::SensorDisconnected : MeasurementStatus::Error;
                        http.end();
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
            Serial.printf("[REMOTE SENSOR] %s %s value=%s status=%s\n", protocol.c_str(), url.c_str(),
                          next.valid ? next.value.numericValue.c_str() : "--", measurementStatusName(next.status));
            vTaskDelay(pdMS_TO_TICKS(5000));
        }
    }
} // namespace prakiva
