#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
namespace prakiva {
void beginNetworkMonitor();
void updateNetworkMonitor();
void addNetworkMonitorStatus(JsonObject data);
bool configureNetworkMonitor(bool enabled, bool useGateway, const String &address, uint32_t intervalCycles, String &error);
}
