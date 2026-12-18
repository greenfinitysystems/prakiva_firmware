#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>
#include "core/prakiva_configuration_contract.h"

namespace prakiva
{
    constexpr const char STORAGE_PARTITION_LABEL[]="spiffs";
    uint32_t configurationRevision();
    bool beginStorage();
    const char *storageStartupError();
    bool configurationBypassed();
    bool savedConfigurationPresent();
    bool recoveryArchivePresent();
    bool exportRecoveryConfiguration(bool archive,String &raw,String &error);
    bool clearUserConfigurationForRecovery(String &error);
    bool bypassUserConfigurationOnce(String &error);
    bool isStorageReady();
    bool saveConfiguration(JsonVariantConst configuration, uint32_t configurationTimestamp, String &errorCode, String &errorMessage);
    bool loadConfigurationJson(String &configurationJson, uint32_t &configurationTimestamp, String &errorCode, String &errorMessage);
}
