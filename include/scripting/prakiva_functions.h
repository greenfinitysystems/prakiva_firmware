#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include "core/prakiva_data_acquisition.h"
namespace prakiva {
bool copyScriptImage(JsonDocument &image);
bool copyEventImage(JsonDocument &image);
bool validateFunctionConfiguration(JsonObjectConst configuration, String &error);
bool applyFunctionConfiguration(JsonObjectConst configuration, String &error);
bool prepareFunctionConfiguration(JsonObjectConst configuration, String &error);
void commitPreparedFunctions();
void discardPreparedFunctions();
bool beginFunctions(String &error);
bool readFunctionNumber(const char *id,const char *field,double &value);
bool copyControlImage(SensorSnapshot &snapshot,JsonDocument &endpoints);
uint64_t controlImageId();
bool isFunctionSensor(const char *componentId);
void updateFunctions(SensorSnapshot &snapshot);
void appendFunctionStatus(JsonObject data);
void appendFunctionCapabilities(JsonObject data);
}
