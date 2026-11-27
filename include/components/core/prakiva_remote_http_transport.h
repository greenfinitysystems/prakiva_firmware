#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include "components/core/prakiva_component_registry.h"

namespace prakiva {
// Shared request builder and HTTP transport for remote sensors and actuators.
// An optional command field may be supplied by an actuator in a later phase.
struct RemoteHttpResult {
    int httpCode = -1;
    String responseBody;
    bool requestStarted = false;
    bool dependencyUnavailable = false;
};

RemoteHttpResult executeRemoteHttpRequest(
    const String &protocol, const String &url, const String &requestConfig,
    ComponentRegistry *registry, bool timeValid, uint32_t unixTime,
    const char *commandField = nullptr, const double *commandValue = nullptr);
}
