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
bool beginDebugFunctions(JsonObjectConst configuration,String &error);
void endDebugFunctions();
bool acquireDebugFunctions(SensorSnapshot &snapshot,JsonDocument &image);
bool evaluateDebugFunctions(JsonDocument &image,JsonArrayConst roots,JsonObject traces,bool recalculate=false,JsonArrayConst overrides=JsonArrayConst());
bool evaluateDebugEvents(JsonDocument &image);
void invalidateDebugEvaluation();
void appendDebugEventState(const char *id,JsonObject trace);
}
