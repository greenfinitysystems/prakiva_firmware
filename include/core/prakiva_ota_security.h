#pragma once
#include <Arduino.h>
namespace prakiva {
constexpr uint32_t OTA_RELEASE_SEQUENCE = 11605;
const char *verifyOtaManifest(const String &manifest, const String &signatureHex, size_t &size, String &sha);
}
