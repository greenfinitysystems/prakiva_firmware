#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
namespace prakiva {
bool beginProcedures(String &error);
bool prepareProcedures(JsonObjectConst configuration, String &error);
void discardPreparedProcedures();
void commitPreparedProcedures();
void updateProcedures();
bool proceduresBusy();
bool procedureRunning(const char *id);
const char *startProcedure(const char *id, uint32_t &invocation);
bool cancelProcedure(const char *id);
void appendProcedures(JsonObject data);
bool procedureCommandAllowed(const char *capability, const char *channel, uint32_t owner);
bool procedureNeedsRefresh(const char *capability, const char *channel);
void procedureCommandAccepted(const char *capability, const char *channel, uint32_t owner);
}
