#pragma once
#if !defined(PRAKIVA_HOST_TEST)
#include <Arduino.h>
#endif
#include <string>
#include <ArduinoJson.h>
namespace prakiva {
// Explicit one-way upgrade in memory. Persistence still uses the existing atomic Apply.
bool migrateSensorSourcesDocument(JsonObject configuration,JsonArrayConst components,std::string &error);
#if !defined(PRAKIVA_HOST_TEST)
bool migrateSensorSources(JsonObject configuration,String &error);
#endif
}
