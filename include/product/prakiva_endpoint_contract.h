#pragma once
#include <ArduinoJson.h>
#include <string>
#include <cmath>
#include <stdint.h>
#if !defined(PRAKIVA_HOST_TEST)
#include <Arduino.h>
#endif

namespace prakiva {
constexpr unsigned ENDPOINT_CONTRACT_VERSION = 2;
constexpr size_t ENDPOINT_BODY_LIMIT = 4096;
bool migrateEndpointConfiguration(JsonObject configuration, std::string &error, unsigned legacyPollSeconds = 5);
#if !defined(PRAKIVA_HOST_TEST)
bool migrateEndpoints(JsonObject configuration, String &error);
#endif
bool endpointIdentifier(const char *text);
bool validateEndpointDeclaration(JsonObjectConst declaration, std::string &error);
bool validateEndpointPolicies(JsonObjectConst configuration, JsonArrayConst capabilities, std::string &error);
bool endpointValues(JsonObjectConst fields, JsonObjectConst input, JsonDocument &output, bool exact = false);
bool endpointArguments(JsonObjectConst declaration, JsonObjectConst supplied, JsonDocument &output, std::string &error);
bool endpointCanBindActuator(JsonObjectConst declaration);
bool endpointSecretMatches(const char *expected, const char *supplied);
inline bool endpointFresh(bool valid, uint64_t now, uint64_t receivedAt, uint32_t maximumAgeSeconds) {
    return valid && (!maximumAgeSeconds || (now>=receivedAt && now-receivedAt < uint64_t(maximumAgeSeconds)*1000ULL));
}
inline uint32_t endpointCooldownRemaining(bool attempted, uint32_t now, uint32_t lastAttempt, uint32_t intervalMs) {
    const uint32_t elapsed = uint32_t(now - lastAttempt);
    return !attempted || elapsed >= intervalMs ? 0 : intervalMs - elapsed;
}

}
