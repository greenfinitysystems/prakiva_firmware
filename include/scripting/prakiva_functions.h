#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include "core/prakiva_data_acquisition.h"
namespace prakiva {
// Owner-loop-only, read-only borrow. Never retain beyond the current operation:
// acquisition or configuration commit may replace the backing runtime.
struct ControlImageView {
    const SensorSnapshot *snapshot=nullptr;
    JsonObjectConst endpoints,events;
};
bool borrowControlImage(ControlImageView &view);
bool copyScriptImage(JsonDocument &image);
bool copyFunctionResult(const char *id,JsonDocument &result);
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
