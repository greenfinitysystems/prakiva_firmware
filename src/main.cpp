#include <Arduino.h>
#include "core/prakiva_reboot.h"

#include "core/prakiva_config.h"
#include "core/prakiva_identity.h"
#include "core/prakiva_wifi.h"
#include "core/prakiva_time.h"
#include "core/prakiva_storage.h"
#include "core/prakiva_indicator.h"
#include "core/prakiva_data_acquisition.h"
#include "core/prakiva_history.h"
#include "core/prakiva_calibration_service.h"

#include "product/prakiva_product_runtime.h"
#include "components/core/prakiva_actuator_driver.h"
#include "scheduler/prakiva_scheduler.h"

#include <LittleFS.h>
#include <Preferences.h>
#include <WiFi.h>
#include <nvs_flash.h>

// The editor configuration is nested JSON; allow adequate stack for bounded parsing.
SET_LOOP_TASK_STACK_SIZE(16 * 1024);

namespace
{
    constexpr unsigned long SERIAL_BAUD_RATE = 115200;

} // namespace

namespace prakiva {
namespace {
    bool rebootPending = false;
    bool factoryResetPending = false;
    unsigned long rebootRequestedAt = 0;
}
void scheduleControllerReboot() { rebootPending = true; rebootRequestedAt = millis(); }
bool scheduleControllerFactoryReset() {
    if (factoryResetPending) return false;
    factoryResetPending = true;
    rebootRequestedAt = millis();
    return true;
}
void processPendingControllerReboot() {
    if (millis() - rebootRequestedAt < 1500UL) return;
    if (factoryResetPending) {
        Serial.println("[FACTORY RESET] Starting destructive erase");
        Serial.flush();
        // Preserve the immutable device identity before erasing the NVS partition.
        const String identity = getDeviceId();
        if (identity.length() != 32) {
            Serial.println("[FACTORY RESET] ABORT: invalid device identity");
            factoryResetPending = false;
            return;
        }
        // Stop the active HTTP/Wi-Fi stack before erasing its NVS state.
        WiFi.disconnect(true, true);
        WiFi.mode(WIFI_OFF);
        LittleFS.end();
        if (!LittleFS.format()) {
            Serial.println("[FACTORY RESET] FAILED: LittleFS format");
            factoryResetPending = false;
            ESP.restart();
            return;
        }
        const esp_err_t erased = nvs_flash_erase();
        const esp_err_t initialized = erased == ESP_OK ? nvs_flash_init() : erased;
        if (initialized != ESP_OK) {
            Serial.printf("[FACTORY RESET] FAILED: NVS erase/init (%d)\n", (int)initialized);
            ESP.restart();
            return;
        }
        Preferences identityStore;
        if (!identityStore.begin("prakiva", false)) {
            Serial.println("[FACTORY RESET] FAILED: identity namespace");
            ESP.restart();
            return;
        }
        const bool restored = identityStore.putString("device_id", identity) > 0 &&
                              identityStore.getString("device_id", "") == identity;
        identityStore.end();
        Serial.println(restored ? "[FACTORY RESET] Complete; rebooting unclaimed" :
                                 "[FACTORY RESET] FAILED: identity restore; rebooting");
        Serial.flush();
        ESP.restart();
        return;
    }
    if (rebootPending) {
        Serial.println("[SYSTEM] Reboot requested; restarting");
        Serial.flush();
        ESP.restart();
    }
}
}

void setup()
{
    Serial.begin(SERIAL_BAUD_RATE);
    delay(500);

    Serial.println();
    Serial.println("Prakiva controller");
    Serial.println("==================");
    prakiva::beginIndicator();
    prakiva::updateIndicator();

    if (!prakiva::beginIdentity())
    {
        Serial.println("[IDENTITY] Initialization FAILED");
        prakiva::setIndicatorFault(prakiva::IndicatorFault::IdentityInitialization);
        return;
    }

    if (!prakiva::beginConfig())
    {
        Serial.println("[CONFIG] Initialization FAILED");
        prakiva::setIndicatorFault(prakiva::IndicatorFault::ConfigurationInitialization);
        return;
    }

    if (!prakiva::beginTime())
    {
        Serial.println("[TIME] Initialization FAILED; continuing without time settings");
    }

    if (!prakiva::beginStorage())
    {
        Serial.println("[STORAGE] Initialization FAILED; configuration persistence unavailable");
        prakiva::setIndicatorFault(prakiva::IndicatorFault::StorageInitialization);
    }

    // LittleFS.remove("/configuration.json");
    // LittleFS.remove("/configuration.bak");
    // LittleFS.remove("/configuration.tmp");

    if (!prakiva::beginProductRuntime())
    {
        Serial.println("[PRODUCT RUNTIME] Initialization FAILED");
        return;
    }

    if (!prakiva::calibration.begin())
        Serial.println("[CALIBRATION] Initialization FAILED; continuing without calibration");

    if (!prakiva::data_acquisition.begin(prakiva::productComponentRegistry()))
    {
        Serial.println("[DATA ACQUISITION] Initialization FAILED");
    }
    if (!prakiva::history.begin(prakiva::productComponentRegistry(), prakiva::activeProductProjections().runtimeManifestJson))
    {
        Serial.println("[HISTORY] Initialization FAILED; controller will continue without history");
    }

    if (!prakiva::scheduler.init())
    {
        Serial.println("[SCHEDULER] Initialization FAILED; controller will continue without policy execution");
    }

    if (!prakiva::beginWifiApi())
    {
        Serial.println("[WIFI] Initialization FAILED");
        return;
    }
}

// Progress actuator-owned operations independently of policy evaluation.
// Registry owns the drivers; no additional actuator state or allocations are needed.
static void updateActuators()
{
    auto &registry = prakiva::productComponentRegistry();
    for (size_t i = 0; i < registry.instanceCount(); ++i)
    {
        const char *id = registry.componentIdAt(i);
        if (!id || registry.getStatus(id) != prakiva::ComponentStatus::Ready)
            continue;
        auto *component = registry.find(id);
        auto *actuator = component ? component->asActuatorDriver() : nullptr;
        if (actuator)
            actuator->update();
    }
}

void loop()
{
    updateActuators();
    prakiva::data_acquisition.get();
    prakiva::history.record();
    prakiva::history.flush();
    prakiva::scheduler.step();
    prakiva::handleWifiApi();
    prakiva::processPendingControllerReboot();
    prakiva::updateIndicator();
    delay(2);
}
