#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
namespace prakiva {
    void appendOtaStatus(JsonObject data);
    void logOtaStatus();
    void pollOta();
    void beginOtaHealth();
    void completeOtaStartup(bool healthy);
    void pollOtaHealth();
    bool otaActivationPending();
    bool otaTrialPending();
    // Called from the serialized controller/API execution context.
    enum class OtaInterlockPhase { Normal, Transfer, ActivationOrTrial };
    OtaInterlockPhase otaInterlockPhase();
    const char *commitOta(const String &token);
    const char *beginOta(const String &token, const String &manifest, const String &signature);
    const char *writeOtaChunk(const String &token, size_t offset, const uint8_t *bytes, size_t size);
    const char *finishOta(const String &token);
    const char *abortOta(const String &token);
    constexpr size_t OTA_CHUNK_MAX = 16384;
}
