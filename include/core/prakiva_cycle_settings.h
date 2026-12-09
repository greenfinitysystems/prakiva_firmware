#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
namespace prakiva {
constexpr uint32_t MIN_CONTROLLER_CYCLE_SECONDS = 1;
constexpr uint32_t MAX_CONTROLLER_CYCLE_SECONDS = 60;
constexpr uint32_t MIN_REMOTE_HTTP_INTERVAL_SECONDS = 1;
constexpr uint32_t MAX_REMOTE_HTTP_INTERVAL_SECONDS = 3600;
constexpr uint32_t DEFAULT_REMOTE_HTTP_INTERVAL_SECONDS = 5;
// Read-only legacy acquisition setting, used only while migrating v1 declarations.
uint32_t remoteSensorIntervalSeconds();
uint32_t outEndpointFloodSeconds();
uint32_t inEndpointFloodSeconds();
bool setEndpointFloodControls(uint32_t outSeconds, uint32_t inSeconds, String &error);
uint32_t controllerCycleSeconds();
bool setControllerCycleSeconds(uint32_t seconds, String &error);
void addControllerCycleStatus(JsonObject data);
}
