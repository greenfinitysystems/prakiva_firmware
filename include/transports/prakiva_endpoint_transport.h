#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include "transports/prakiva_transport_contract.h"
namespace prakiva {
// Borrowed immutable declaration and owned worker request strings; valid only for this call.
struct EndpointExchangeRequest {
    JsonObjectConst declaration;
    const String &requestConfig;
    bool timeValid;
    uint32_t unixTime;
    const String &arguments;
    const String &argumentSchema;
};
struct EndpointExchangeResult {
    int statusCode=-1;
    bool succeeded=false;
    bool timedOut=false;
    const char *failureState="TRANSPORT_ERROR";
    String responseBody;
};
// Static providers; no heap registry or per-endpoint provider instances.
// exchange runs on an existing OUT worker, never the owner loop. service is owner-loop only.
struct EndpointTransportProvider {
    const char *id;
    bool (*begin)();
    void (*service)();
    EndpointExchangeResult (*exchange)(const EndpointExchangeRequest &);
    const char *(*operation)(const String &,JsonObjectConst,JsonObject);
    void (*capabilities)(JsonObject);
};
bool beginEndpointTransports(const char *&failedProvider);
void serviceEndpointTransports();
EndpointExchangeResult executeEndpointTransport(const EndpointExchangeRequest &request);
const char *endpointTransportOperation(const String &operation,JsonObjectConst request,JsonObject response);
void appendEndpointTransportCapabilities(JsonObject data);
}
