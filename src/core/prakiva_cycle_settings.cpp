#include "core/prakiva_cycle_settings.h"
#include <Preferences.h>
namespace prakiva {
namespace {
uint32_t getInterval(const char *key) {
    Preferences p;
    if (!p.begin("prakiva_http", true)) return DEFAULT_REMOTE_HTTP_INTERVAL_SECONDS;
    uint32_t value = p.getUInt(key, DEFAULT_REMOTE_HTTP_INTERVAL_SECONDS);
    p.end();
    return value >= MIN_REMOTE_HTTP_INTERVAL_SECONDS && value <= MAX_REMOTE_HTTP_INTERVAL_SECONDS ? value : DEFAULT_REMOTE_HTTP_INTERVAL_SECONDS;
}
}
uint32_t remoteSensorIntervalSeconds() { return getInterval("sensor_s"); }
uint32_t remoteActuatorIntervalSeconds() { return getInterval("actuator_s"); }
bool setRemoteHttpIntervals(uint32_t sensorSeconds, uint32_t actuatorSeconds, String &error) {
    if (sensorSeconds < MIN_REMOTE_HTTP_INTERVAL_SECONDS || sensorSeconds > MAX_REMOTE_HTTP_INTERVAL_SECONDS ||
        actuatorSeconds < MIN_REMOTE_HTTP_INTERVAL_SECONDS || actuatorSeconds > MAX_REMOTE_HTTP_INTERVAL_SECONDS) {
        error = "Remote HTTP intervals must be between 1 and 3600 seconds";
        return false;
    }
    Preferences p;
    if (!p.begin("prakiva_http", false)) { error = "Cannot open HTTP timing settings"; return false; }
    const bool sensorOk = p.putUInt("sensor_s", sensorSeconds) == sizeof(uint32_t);
    const bool actuatorOk = p.putUInt("actuator_s", actuatorSeconds) == sizeof(uint32_t);
    p.end();
    if (!sensorOk || !actuatorOk) { error = "Cannot persist HTTP timing settings"; return false; }
    return true;
}
uint32_t controllerCycleSeconds() {
    Preferences p;
    if (!p.begin("prakiva_cycle", true)) return 1;
    const uint32_t value = p.getUInt("seconds", 1);
    p.end();
    return value >= MIN_CONTROLLER_CYCLE_SECONDS && value <= MAX_CONTROLLER_CYCLE_SECONDS ? value : 1;
}
bool setControllerCycleSeconds(uint32_t seconds, String &error) {
    if (seconds < MIN_CONTROLLER_CYCLE_SECONDS || seconds > MAX_CONTROLLER_CYCLE_SECONDS) {
        error = "controller_cycle_seconds must be between 1 and 60";
        return false;
    }
    Preferences p;
    if (!p.begin("prakiva_cycle", false)) { error = "Cannot open cycle settings"; return false; }
    const bool ok = p.putUInt("seconds", seconds) == sizeof(uint32_t);
    p.end();
    if (!ok) error = "Cannot persist cycle settings";
    return ok;
}
void addControllerCycleStatus(JsonObject data) {
    data["controller_cycle_seconds"] = controllerCycleSeconds();
    data["minimum_seconds"] = MIN_CONTROLLER_CYCLE_SECONDS;
    data["maximum_seconds"] = MAX_CONTROLLER_CYCLE_SECONDS;
    data["remote_sensor_interval_seconds"] = remoteSensorIntervalSeconds();
    data["remote_actuator_interval_seconds"] = remoteActuatorIntervalSeconds();
    data["remote_interval_minimum_seconds"] = MIN_REMOTE_HTTP_INTERVAL_SECONDS;
    data["remote_interval_maximum_seconds"] = MAX_REMOTE_HTTP_INTERVAL_SECONDS;
}
}
