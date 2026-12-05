#include "core/prakiva_psram_allocator.h"
#include "components/core/prakiva_remote_http_transport.h"
#include "core/prakiva_data_acquisition.h"
#include <memory>
#include <new>
#include "core/prakiva_time.h"
#include <HTTPClient.h>
#include <cmath>
#include <time.h>
#include <cstdlib>

namespace prakiva {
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
RemoteHttpResult executeRemoteHttpRequest(
    const String &protocol, const String &url, const String &requestConfig,
    ComponentRegistry * /*registry*/, bool timeValid, uint32_t unixTime,
    const char *commandField, const double *commandValue)
{
    RemoteHttpResult result;
    if ((protocol != "http-get" && protocol != "http-post") || url.isEmpty())
        return result;
    HTTPClient http;
    http.setTimeout(2000);
                    JsonDocument config{prakiva::psramJsonAllocator()};
                    deserializeJson(config, requestConfig);
                    JsonObjectConst requestSettings = config.as<JsonObjectConst>();
                    JsonDocument request{prakiva::psramJsonAllocator()};
                    JsonObject payload = request.to<JsonObject>();
                    JsonObjectConst extra = requestSettings["additional_json"].as<JsonObjectConst>();
                    for (JsonPairConst field : extra)
                        payload[field.key().c_str()].set(field.value());
                    JsonArrayConst mappings = requestSettings["sensor_mappings"].as<JsonArrayConst>();
                    // Allocate only for enabled mappings; never put a full snapshot on the worker stack.
                    std::unique_ptr<SensorSnapshot> snapshot;
                    for (JsonVariantConst item : mappings)
                    {
                        if (item["include"].is<bool>() && !item["include"].as<bool>())
                            continue;
                        const char *id = item["component_id"] | "";
                        const char *field = item["field"] | "";
                        if (!snapshot)
                        {
                            snapshot.reset(new (std::nothrow) SensorSnapshot);
                            if (!snapshot || !copySensorSnapshot(*snapshot))
                            {
                                result.dependencyUnavailable = true;
                                Serial.println("[REMOTE_HTTP] Measurement snapshot unavailable; request suppressed");
                                return result;
                            }
                        }
                        const SensorSnapshotEntry *entry = nullptr;
                        for (size_t i = 0; i < snapshot->sensorCount; ++i)
                            if (snapshot->sensors[i].componentId == id)
                            { entry = &snapshot->sensors[i]; break; }
                        if (entry && entry->readSucceeded && entry->rawReading.valid &&
                            entry->rawReading.status == MeasurementStatus::Ok && *field)
                        {
                            const char *text = entry->rawReading.value.numericValue.c_str();
                            char *end = nullptr;
                            const double value = strtod(text, &end);
                            if (end != text && *end == '\0' && std::isfinite(value))
                            {
                                payload[field] = value;
                                continue;
                            }
                        }
                        result.dependencyUnavailable = true;
                        Serial.printf("[REMOTE_HTTP] Dependency unavailable: %s -> %s; request suppressed\n", id, field);
                        return result;
                    }
                    snapshot.reset(); // Release before network I/O.
                    const bool includeTime = requestSettings["include_controller_time"].isUnbound() ||
                                             requestSettings["include_controller_time"].as<bool>();
                    if (timeValid && includeTime)
                        payload["controller_time"] = isoControllerTime(unixTime);
                    if (commandField && *commandField && commandValue && std::isfinite(*commandValue))
                        payload[commandField] = *commandValue;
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

                        result.requestStarted = true;
                        result.httpCode = code;
                        if (code == HTTP_CODE_OK)
                            result.responseBody = http.getString();
                        else
                            Serial.printf("[REMOTE_HTTP] Request failed: protocol=%s code=%d\n", protocol.c_str(), code);
                        http.end();
                    }
                    else
                        Serial.println("[REMOTE_HTTP] Request not started (URL length or HTTP begin failure)");
    return result;
}
} // namespace prakiva
