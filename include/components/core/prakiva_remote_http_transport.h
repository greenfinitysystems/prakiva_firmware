#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

namespace prakiva {
// Shared request builder and HTTP transport, called only by ResourceManager workers.
struct RemoteHttpResult {
    int httpCode = -1;
    String responseBody;
    bool requestStarted = false;
    bool dependencyUnavailable = false;
};

bool buildRemotePayload(const String &requestConfig,bool timeValid,uint32_t unixTime,const char *commandField,const double *commandValue,const String &argumentsJson,const String &argumentSchemaJson,JsonDocument &request,RemoteHttpResult &result);
RemoteHttpResult executeRemoteHttpRequest(
    const String &protocol, const String &url, const String &requestConfig,
    bool timeValid, uint32_t unixTime,
    const char *commandField = nullptr, const double *commandValue = nullptr,
    const String &argumentsJson = "{}", const String &argumentSchemaJson = "{}");
}
