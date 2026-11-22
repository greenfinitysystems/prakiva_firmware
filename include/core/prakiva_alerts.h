#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
namespace prakiva {
// Durable, bounded event mailbox. Not an active-fault state registry.
bool beginAlerts();
bool queueAlert(const char *code, const String &source, const String &message);
void addQueuedAlerts(JsonObject data);
bool acknowledgeAlerts(uint32_t throughId, uint32_t &removed);
}
