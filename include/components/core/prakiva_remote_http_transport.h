#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

namespace prakiva {
// Shared bounded endpoint payload builder and backend result. HTTP and BLE adapters
// translate this low-level result into the common EndpointExchangeResult.
struct EndpointBackendResult {
    int statusCode = -1;
    String responseBody;
    bool requestStarted = false;
    bool dependencyUnavailable = false;
};

bool buildEndpointPayload(const String &requestConfig,bool timeValid,uint32_t unixTime,const char *commandField,const double *commandValue,const String &argumentsJson,const String &argumentSchemaJson,JsonDocument &request,EndpointBackendResult &result);
EndpointBackendResult executeRemoteHttpRequest(
    const String &protocol, const String &url, const String &requestConfig,
    bool timeValid, uint32_t unixTime,
    const char *commandField = nullptr, const double *commandValue = nullptr,
    const String &argumentsJson = "{}", const String &argumentSchemaJson = "{}");
}
