#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
namespace prakiva {
bool debugActive();
void updateDebug();
// Serialized owner-loop API. Policy evaluation never dispatches actuator commands;
// debug_fetch is a separate, explicit real OUT request.
const char *debugOperation(const String &operation, JsonObjectConst request, JsonObject response);
}
