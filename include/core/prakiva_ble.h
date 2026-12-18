#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include "components/core/prakiva_remote_http_transport.h"
namespace prakiva {
bool beginBle();
void serviceBle(); // Owner-loop delivery only; callbacks never mutate endpoint caches.
const char *bleOperation(const String &operation,JsonObjectConst request,JsonObject response);
EndpointBackendResult executeBleRequest(JsonObjectConst endpoint,const String &requestConfig,bool timeValid,uint32_t unixTime,const String &arguments,const String &schema);
}
