#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
namespace prakiva {
constexpr uint32_t MIN_CONTROLLER_CYCLE_SECONDS = 1;
constexpr uint32_t MAX_CONTROLLER_CYCLE_SECONDS = 60;
constexpr uint32_t MIN_REMOTE_HTTP_INTERVAL_SECONDS = 1;
constexpr uint32_t MAX_REMOTE_HTTP_INTERVAL_SECONDS = 3600;
constexpr uint32_t DEFAULT_REMOTE_HTTP_INTERVAL_SECONDS = 5;
uint32_t remoteSensorIntervalSeconds();
uint32_t remoteActuatorIntervalSeconds();
bool setRemoteHttpIntervals(uint32_t sensorSeconds, uint32_t actuatorSeconds, String &error);
uint32_t controllerCycleSeconds();
bool setControllerCycleSeconds(uint32_t seconds, String &error);
void addControllerCycleStatus(JsonObject data);
}
