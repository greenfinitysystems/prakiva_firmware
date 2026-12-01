#pragma once
#include <Arduino.h>
#include <esp_partition.h>
namespace prakiva {
const char *verifyOtaManifest(const String &manifest, const String &signatureHex, size_t &size, String &sha);
const char *verifyStagedIdentity(const esp_partition_t *partition, size_t size, const String &manifest);
}
