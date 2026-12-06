#include "core/prakiva_network_monitor.h"
#include "scripting/prakiva_functions.h"
#include <Arduino.h>
#include <esp_timer.h>
#include "core/prakiva_system_diagnostics.h"
#include "core/prakiva_reboot.h"

#include "core/prakiva_config.h"
#include "core/prakiva_identity.h"
#include "core/prakiva_ota.h"
#include "core/prakiva_wifi.h"
#include "core/prakiva_time.h"
#include "core/prakiva_storage.h"
#include "core/prakiva_indicator.h"
#include "core/prakiva_data_acquisition.h"
#include "core/prakiva_history.h"
#include "core/prakiva_calibration_service.h"
#include "core/prakiva_alerts.h"
#include "core/prakiva_boot_log.h"

#include "product/prakiva_product_runtime.h"
#include "product/prakiva_resource_manager.h"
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

namespace prakiva
{
    namespace
    {
        bool rebootPending = false;
        bool factoryResetPending = false;
        unsigned long rebootRequestedAt = 0;
    }
    bool controllerRebootPending() { return rebootPending || factoryResetPending; }
    void scheduleControllerReboot()
    {
        rebootPending = true;
        rebootRequestedAt = millis();
    }
    bool scheduleControllerFactoryReset()
    {
        if (controllerRebootPending() || otaInterlockPhase() != OtaInterlockPhase::Normal)
            return false;
        factoryResetPending = true;
        rebootRequestedAt = millis();
        return true;
    }
    void processPendingControllerReboot()
    {
        if (millis() - rebootRequestedAt < 1500UL)
            return;
        if (factoryResetPending)
        {
            Serial.println("[FACTORY RESET] Starting destructive erase");
            Serial.flush();
            // Preserve the immutable device identity before erasing the NVS partition.
            const String identity = getDeviceId();
            if (identity.length() != 32)
            {
                Serial.println("[FACTORY RESET] ABORT: invalid device identity");
                factoryResetPending = false;
                return;
            }
            // Stop the active HTTP/Wi-Fi stack before erasing its NVS state.
            WiFi.disconnect(true, true);
            WiFi.mode(WIFI_OFF);
            LittleFS.end();
            if (!LittleFS.format())
            {
                Serial.println("[FACTORY RESET] FAILED: LittleFS format");
                factoryResetPending = false;
                ESP.restart();
                return;
            }
            const esp_err_t erased = nvs_flash_erase();
            const esp_err_t initialized = erased == ESP_OK ? nvs_flash_init() : erased;
            if (initialized != ESP_OK)
            {
                Serial.printf("[FACTORY RESET] FAILED: NVS erase/init (%d)\n", (int)initialized);
                ESP.restart();
                return;
            }
            Preferences identityStore;
            if (!identityStore.begin("prakiva", false))
            {
                Serial.println("[FACTORY RESET] FAILED: identity namespace");
                ESP.restart();
                return;
            }
            const bool restored = identityStore.putString("device_id", identity) > 0 &&
                                  identityStore.getString("device_id", "") == identity;
            identityStore.end();
            Serial.println(restored ? "[FACTORY RESET] Complete; rebooting unclaimed" : "[FACTORY RESET] FAILED: identity restore; rebooting");
            Serial.flush();
            ESP.restart();
            return;
        }
        if (rebootPending)
        {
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
    prakiva::beginSystemDiagnostics();
    Serial.println("==================");
    prakiva::beginOtaHealth();
    prakiva::logOtaStatus();
    prakiva::beginIndicator();
    prakiva::updateIndicator();

    // Mount before NVS identity/configuration/time and product initialization.
    // A mount failure cannot itself be written to LittleFS; preserve data (no auto-format).
    const bool storageOk = prakiva::beginStorage();
    if (storageOk)
    {
        if (!prakiva::beginBootLog())
            Serial.println("[BOOT LOG] Unable to persist startup record");
    }
    else
    {
        Serial.println("[STORAGE] Initialization FAILED; boot log unavailable");
        prakiva::setIndicatorFault(prakiva::IndicatorFault::StorageInitialization);
    }

    if (!prakiva::beginIdentity())
    {
        Serial.println("[IDENTITY] Initialization FAILED");
        prakiva::bootLogFailure("identity", "Device identity initialization failed");
        prakiva::setIndicatorFault(prakiva::IndicatorFault::IdentityInitialization);
        prakiva::completeOtaStartup(false);
        return;
    }

    prakiva::bootLogInfo("identity", "Device identity initialized");

    if (!prakiva::beginConfig())
    {
        Serial.println("[CONFIG] Initialization FAILED");
        prakiva::bootLogFailure("configuration", "NVS setup configuration initialization failed");
        prakiva::setIndicatorFault(prakiva::IndicatorFault::ConfigurationInitialization);
        prakiva::completeOtaStartup(false);
        return;
    }

    prakiva::bootLogInfo("configuration", "NVS setup configuration initialized");

    if (!prakiva::beginTime())
    {
        Serial.println("[TIME] Initialization FAILED; continuing without time settings");
        prakiva::bootLogWarning("time", "Time initialization failed; continuing");
    }

    prakiva::bootLogInfo("time", prakiva::isClockValid() ? "System clock valid after time initialization" : "System clock not yet valid; timestamp may become available after synchronization");

    prakiva::beginNetworkMonitor();
    prakiva::bootLogInfo("network_monitor", "Network monitoring initialized");

    if (!prakiva::beginAlerts())
    {
        Serial.println("[ALERTS] Mailbox unavailable; alerts will not be retained");
        prakiva::bootLogWarning("alerts", "Persistent alert mailbox unavailable");
    }

    else
        prakiva::bootLogInfo("alerts", "Persistent alert mailbox initialized");

    // LittleFS.remove("/configuration.json");
    // LittleFS.remove("/configuration.bak");
    // LittleFS.remove("/configuration.tmp");

    if (!prakiva::beginProductRuntime())
    {
        Serial.println("[PRODUCT RUNTIME] Initialization FAILED");
        prakiva::bootLogFailure("product_runtime", "Product runtime initialization failed");
        prakiva::completeOtaStartup(false);
        return;
    }

    prakiva::bootLogInfo("product_runtime", "Product runtime initialized");
    const bool calibrationOk = prakiva::calibration.begin();
    if (!calibrationOk)
    {
        Serial.println("[CALIBRATION] Initialization FAILED; continuing without calibration");
        prakiva::bootLogWarning("calibration", "Calibration initialization failed");
    }

    else
        prakiva::bootLogInfo("calibration", "Sensor calibration initialized");

    const bool acquisitionOk = prakiva::data_acquisition.begin(prakiva::productComponentRegistry());
    if (!acquisitionOk)
    {
        Serial.println("[DATA ACQUISITION] Initialization FAILED");
        prakiva::bootLogWarning("data_acquisition", "Data acquisition initialization failed");
    }
    else
        prakiva::bootLogInfo("data_acquisition", "Sensor acquisition initialized");

    // Endpoint state is initialized after acquisition; IN workers operate independently.
    const bool resourcesOk = prakiva::resourceManager.begin(prakiva::productResourceRegistry());
    if (!resourcesOk) {
        Serial.println("[RESOURCE MANAGER] Initialization FAILED; endpoints unavailable");
        prakiva::bootLogWarning("resource_manager", "Endpoint runtime initialization failed");
    } else {
        prakiva::bootLogInfo("resource_manager", "Endpoint runtime initialized; IN execution enabled");
    }

    String functionError;
    if(!prakiva::beginFunctions(functionError)) prakiva::bootLogWarning("functions",functionError);
    const bool historyOk = prakiva::history.begin(prakiva::productComponentRegistry(), prakiva::activeProductProjections().runtimeManifestJson);
    if (!historyOk)
    {
        Serial.println("[HISTORY] Initialization FAILED; controller will continue without history");
        prakiva::bootLogWarning("history", "History initialization failed");
    }

    else
        prakiva::bootLogInfo("history", "Sensor history initialized");

    const bool schedulerOk = prakiva::scheduler.init();
    if (!schedulerOk)
    {
        Serial.println("[SCHEDULER] Initialization FAILED; controller will continue without policy execution");
        prakiva::bootLogWarning("scheduler", "Scheduler initialization failed");
    }

    else
        prakiva::bootLogInfo("scheduler", "Scheduler initialized");

    if (!prakiva::beginWifiApi())
    {
        Serial.println("[WIFI] Initialization FAILED");
        prakiva::bootLogFailure("wifi_api", "Wi-Fi API initialization failed");
        prakiva::completeOtaStartup(false);
        return;
    }
    prakiva::bootLogInfo("wifi_api", "Wi-Fi API initialized; network connectivity may still be pending");
    prakiva::finishBootLog();
    const bool policiesOk = prakiva::scheduler.startupPoliciesHealthy();
    Serial.printf("[OTA] Startup checks: storage=%d acquisition=%d scheduler=%d policies=%d calibration=%d history=%d\n",
                  storageOk, acquisitionOk, schedulerOk, policiesOk, calibrationOk, historyOk);
    prakiva::completeOtaStartup(storageOk && acquisitionOk && schedulerOk &&
                                policiesOk && calibrationOk && historyOk);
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
    const uint64_t loopStart = esp_timer_get_time();
    updateActuators();
    prakiva::data_acquisition.get();
    prakiva::history.record();
    prakiva::history.flush();
    prakiva::scheduler.step();
    prakiva::recordControlDuration(esp_timer_get_time() - loopStart);
    prakiva::handleWifiApi();
    prakiva::updateNetworkMonitor();
    prakiva::processPendingControllerReboot();
    prakiva::updateIndicator();
    prakiva::pollOtaHealth();
    delay(2);
    prakiva::recordLoopDuration(esp_timer_get_time() - loopStart);
    prakiva::printSystemDiagnosticsPeriodically();
}
