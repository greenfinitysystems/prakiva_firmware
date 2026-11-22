#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
namespace prakiva {
// A bounded, persistent record of the CURRENT startup, not a serial-console transcript.
// If storage cannot mount, no boot record can be persisted.
bool beginBootLog();
void bootLogInfo(const char *stage, const String &message);
void bootLogWarning(const char *stage, const String &message);
void bootLogFailure(const char *stage, const String &message);
void finishBootLog();
void addLastBootLog(JsonObject data);
}
