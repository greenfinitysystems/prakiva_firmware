#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
namespace prakiva {
bool recoveryActive();
void enterConfigurationRecovery(const char *layer,const char *stage,const String &reason);
void appendRecoveryStatus(JsonObject data);
bool recoveryOperationAllowed(const String &operation);
bool validateCompiledConfiguration(JsonObjectConst configuration,String &error);
}
