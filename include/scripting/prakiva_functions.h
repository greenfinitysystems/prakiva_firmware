#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include "core/prakiva_data_acquisition.h"
namespace prakiva {
bool validateFunctionConfiguration(JsonObjectConst configuration, String &error);
bool applyFunctionConfiguration(JsonObjectConst configuration, String &error);
bool beginFunctions(String &error);
bool isFunctionSensor(const char *componentId);
void updateFunctions(SensorSnapshot &snapshot);
void appendFunctionStatus(JsonObject data);
void appendFunctionCapabilities(JsonObject data);
}
