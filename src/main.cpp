#include "core/prakiva_recovery.h"
#include "core/prakiva_log.h"
#include "core/prakiva_debug.h"
#include "transports/prakiva_endpoint_transport.h"
#include "scripting/prakiva_procedures.h"
#include "core/prakiva_network_monitor.h"
#include "scripting/prakiva_functions.h"
#include <Arduino.h>
#include <esp_timer.h>
#include "core/prakiva_system_diagnostics.h"
#include "core/prakiva_reboot.h"

#include "core/prakiva_config.h"
#include "core/prakiva_cycle_settings.h"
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
            PRAKIVA_LOGI("RESET", "Starting destructive erase");
            Serial.flush();
            // Preserve the immutable device identity before erasing the NVS partition.
            const String identity = getDeviceId();
            if (identity.length() != 32)
            {
                PRAKIVA_LOGW("RESET", "ABORT: invalid device identity");
                factoryResetPending = false;
                return;
            }
            // Stop the active HTTP/Wi-Fi stack before erasing its NVS state.
            WiFi.disconnect(true, true);
            WiFi.mode(WIFI_OFF);
            LittleFS.end();
            if (!LittleFS.format())
            {
                PRAKIVA_LOGE("RESET", "LittleFS format failed");
                factoryResetPending = false;
                ESP.restart();
                return;
            }
            const esp_err_t erased = nvs_flash_erase();
            const esp_err_t initialized = erased == ESP_OK ? nvs_flash_init() : erased;
            if (initialized != ESP_OK)
            {
                PRAKIVA_LOGE("RESET", "NVS erase/init failed (%d)", (int)initialized);
                ESP.restart();
                return;
            }
            Preferences identityStore;
            if (!identityStore.begin("prakiva", false))
            {
                PRAKIVA_LOGE("RESET", "Cannot open identity namespace");
                ESP.restart();
                return;
            }
            const bool restored = identityStore.putString("device_id", identity) > 0 &&
                                  identityStore.getString("device_id", "") == identity;
            identityStore.end();
            if(restored)PRAKIVA_LOGI("RESET", "Complete; rebooting unclaimed");
            else PRAKIVA_LOGE("RESET", "Identity restore failed; rebooting");
            Serial.flush();
            ESP.restart();
            return;
        }
        if (rebootPending)
        {
            PRAKIVA_LOGI("SYSTEM", "Reboot requested; restarting");
            Serial.flush();
            ESP.restart();
        }
    }
}

static void startRecoveryApi(const char *layer,const char *stage,const String &message){
    prakiva::enterConfigurationRecovery(layer,stage,message);
    if(!prakiva::beginWifiApi())prakiva::bootLogFailure("wifi_api","Recovery HTTP service could not start; use USB recovery");
    prakiva::finishBootLog();prakiva::completeOtaStartup(false);
}

void setup()
{
    Serial.begin(SERIAL_BAUD_RATE);
    delay(500);

    PRAKIVA_LOGI("BOOT", "PRAKIVA starting; developer=%d log_level=%d", PRAKIVA_DEVELOPER_BUILD, PRAKIVA_LOG_LEVEL);
    prakiva::beginSystemDiagnostics();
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
            PRAKIVA_LOGE("BOOT", "Unable to persist startup record");
    }
    else
    {
        PRAKIVA_LOGE("STORAGE", "Initialization failed; boot log unavailable");
        prakiva::setIndicatorFault(prakiva::IndicatorFault::StorageInitialization);
    }

    if (!prakiva::beginIdentity())
    {
        PRAKIVA_LOGE("IDENTITY", "Initialization failed");
        prakiva::bootLogFailure("identity", "Device identity initialization failed");
        prakiva::enterConfigurationRecovery("system","identity","Device identity initialization failed; repair through USB");
        prakiva::setIndicatorFault(prakiva::IndicatorFault::IdentityInitialization);
        prakiva::completeOtaStartup(false);
        return;
    }

    prakiva::bootLogInfo("identity", "Device identity initialized");

    if (!prakiva::beginConfig())
    {
        PRAKIVA_LOGE("CONFIG", "Initialization failed");
        prakiva::bootLogFailure("configuration", "NVS setup configuration initialization failed");
        prakiva::enterConfigurationRecovery("system","owner_configuration","Owner/setup settings unavailable; repair through USB");
        prakiva::setIndicatorFault(prakiva::IndicatorFault::ConfigurationInitialization);
        prakiva::completeOtaStartup(false);
        return;
    }

    prakiva::bootLogInfo("configuration", "NVS setup configuration initialized");
    if(!storageOk){startRecoveryApi("storage","storage_initialization",prakiva::storageStartupError());return;}

    if (!prakiva::beginTime())
    {
        PRAKIVA_LOGE("TIME", "Initialization failed; continuing without time settings");
        prakiva::bootLogWarning("time", "Time initialization failed; continuing");
    }

    prakiva::bootLogInfo("time", prakiva::isClockValid() ? "System clock valid after time initialization" : "System clock not yet valid; timestamp may become available after synchronization");

    prakiva::beginNetworkMonitor();
    prakiva::bootLogInfo("network_monitor", "Network monitoring initialized");

    if (!prakiva::beginAlerts())
    {
        PRAKIVA_LOGW("ALERTS", "Mailbox unavailable; alerts will not be retained");
        prakiva::bootLogWarning("alerts", "Persistent alert mailbox unavailable");
    }

    else
        prakiva::bootLogInfo("alerts", "Persistent alert mailbox initialized");

    if (!prakiva::beginProductRuntime())
    {
        PRAKIVA_LOGE("PRODUCT", "Initialization failed");
        prakiva::bootLogFailure("product_runtime", "Product runtime initialization failed");
        startRecoveryApi("configuration","product_runtime","Product startup failed; inspect recovery diagnostics");
        return;
    }

    prakiva::bootLogInfo("product_runtime", "Product runtime initialized");
    if(prakiva::configurationBypassed()){startRecoveryApi("user_configuration","bypass_once","Stored user configuration was bypassed for this boot. Base product initialized safely; automation remains stopped and saved data is untouched. Reboot retries the saved model.");return;}
    const bool calibrationOk = prakiva::calibration.begin();
    if (!calibrationOk)
    {
        PRAKIVA_LOGE("CALIBRATION", "Initialization failed; continuing without calibration");
        prakiva::bootLogWarning("calibration", "Calibration initialization failed");
    }

    else
        prakiva::bootLogInfo("calibration", "Sensor calibration initialized");

    const bool acquisitionOk = prakiva::data_acquisition.begin(prakiva::productComponentRegistry());
    if (!acquisitionOk)
    {
        PRAKIVA_LOGE("SENSORS", "Initialization failed");
        prakiva::bootLogWarning("data_acquisition", "Data acquisition initialization failed");
    }
    else
        prakiva::bootLogInfo("data_acquisition", "Sensor acquisition initialized");

    String functionError;
    const bool functionsOk=prakiva::beginFunctions(functionError);
    if(!functionsOk){PRAKIVA_LOGE("LUA", "Function initialization failed: %s",functionError.c_str());prakiva::bootLogWarning("functions",functionError);}
    String procedureError;const bool proceduresOk=prakiva::beginProcedures(procedureError);
    if(!proceduresOk){PRAKIVA_LOGE("LUA", "Procedure initialization failed: %s",procedureError.c_str());prakiva::bootLogFailure("procedures",procedureError);}
    if(!functionsOk||!proceduresOk){startRecoveryApi("user_configuration",functionsOk?"procedures":"functions",functionsOk?procedureError:functionError);return;}
    const bool historyOk = prakiva::history.begin(prakiva::productComponentRegistry(), prakiva::activeProductDefinition().document.as<JsonObjectConst>());
    if (!historyOk)
    {
        PRAKIVA_LOGE("HISTORY", "Initialization failed; controller will continue without history");
        prakiva::bootLogWarning("history", "History initialization failed");
    }

    else
        prakiva::bootLogInfo("history", "Sensor history initialized");

    const bool schedulerOk = prakiva::scheduler.init();
    if (!schedulerOk)
    {
        PRAKIVA_LOGE("SCHEDULER", "Initialization failed; controller will continue without policy execution");
        prakiva::bootLogWarning("scheduler", "Scheduler initialization failed");
    }

    else
        prakiva::bootLogInfo("scheduler", "Scheduler initialized");

    if(!acquisitionOk||!schedulerOk||!prakiva::scheduler.startupPoliciesHealthy()){
        startRecoveryApi("user_configuration","control_initialization","Acquisition or configured policies failed startup validation. Inspect the boot log for the rejected object.");return;
    }
    const char *failedTransport=nullptr;
    if(!prakiva::beginEndpointTransports(failedTransport)){startRecoveryApi("runtime",failedTransport,"Endpoint transport initialization failed; inspect available memory and transport configuration");return;}

    // Endpoint state is initialized after acquisition; OUT workers operate independently; IN routes publish caches.
    const bool resourcesOk = prakiva::resourceManager.begin(prakiva::productResourceRegistry());
    if (!resourcesOk) {
        PRAKIVA_LOGE("ENDPOINTS", "Initialization failed; endpoints unavailable");
        prakiva::bootLogWarning("resource_manager", "Endpoint runtime initialization failed");
    } else {
        prakiva::bootLogInfo("resource_manager", "Endpoint runtime initialized; IN execution enabled");
    }

    if(!resourcesOk){startRecoveryApi("runtime","endpoints","Endpoint runtime initialization failed");return;}
    if (!prakiva::beginWifiApi())
    {
        PRAKIVA_LOGE("WIFI", "Initialization failed");
        prakiva::bootLogFailure("wifi_api", "Wi-Fi API initialization failed");
        prakiva::completeOtaStartup(false);
        return;
    }
    prakiva::bootLogInfo("wifi_api", "Wi-Fi API initialized; network connectivity may still be pending");
    prakiva::finishBootLog();
    const bool policiesOk = prakiva::scheduler.startupPoliciesHealthy();
    prakiva::markConfigurationStartupHealthy(storageOk&&acquisitionOk&&functionsOk&&proceduresOk&&schedulerOk&&policiesOk);
    PRAKIVA_LOGD("BOOT", "Startup checks: storage=%d acquisition=%d scheduler=%d policies=%d calibration=%d history=%d",
                  storageOk, acquisitionOk, schedulerOk, policiesOk, calibrationOk, historyOk);
    prakiva::completeOtaStartup(storageOk && acquisitionOk && schedulerOk && functionsOk && proceduresOk &&
                                policiesOk && calibrationOk && historyOk);
    if(storageOk&&acquisitionOk&&functionsOk&&proceduresOk&&schedulerOk&&policiesOk&&calibrationOk&&historyOk&&resourcesOk)
        PRAKIVA_LOGI("BOOT", "Ready; controller_cycle_seconds=%lu", (unsigned long)prakiva::controllerCycleSeconds());
    else PRAKIVA_LOGW("BOOT", "Started with unavailable services; inspect system diagnostics and startup log");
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

// Physical USB recovery is deliberately limited to the already-stopped state.
static void serviceRecoveryConsole(){
    if(!prakiva::recoveryActive())return;
    static char command[40]={};static size_t used=0;
    for(unsigned n=0;n<16&&Serial.available();++n){
        const int ch=Serial.read();if(ch=='\r')continue;
        if(ch=='\n'){
            command[used]=0;String error;
            if(!strcmp(command,"RECOVERY CLEAR")){if(prakiva::clearUserConfigurationForRecovery(error))PRAKIVA_LOGI("RECOVERY","User configuration quarantined; use RECOVERY REBOOT");else PRAKIVA_LOGE("RECOVERY","Clear failed: %s",error.c_str());}
            else if(!strcmp(command,"RECOVERY BYPASS")){if(prakiva::bypassUserConfigurationOnce(error))PRAKIVA_LOGI("RECOVERY","One-boot bypass prepared; use RECOVERY REBOOT");else PRAKIVA_LOGE("RECOVERY","Bypass failed: %s",error.c_str());}
            else if(!strcmp(command,"RECOVERY REBOOT"))prakiva::scheduleControllerReboot();
            used=0;
        }else if(used+1<sizeof(command))command[used++]=static_cast<char>(ch);else used=0;
    }
}

void loop()
{
    serviceRecoveryConsole();
    const uint64_t loopStart = esp_timer_get_time();
    prakiva::beginLoopTiming(loopStart);
    if(!prakiva::recoveryActive())prakiva::updateDebug();
    if(!prakiva::recoveryActive()&&!prakiva::debugActive())updateActuators();
    prakiva::markLoopStage(prakiva::LoopStage::Actuators);
    if(!prakiva::recoveryActive()&&!prakiva::debugActive())prakiva::updateProcedures();
    prakiva::markLoopStage(prakiva::LoopStage::Procedures);
    if(!prakiva::recoveryActive()&&!prakiva::debugActive())prakiva::data_acquisition.get();
    prakiva::markLoopStage(prakiva::LoopStage::Acquisition);
    if(!prakiva::recoveryActive()&&!prakiva::debugActive())prakiva::history.record();
    prakiva::markLoopStage(prakiva::LoopStage::HistoryRecord);
    prakiva::history.flush();
    prakiva::markLoopStage(prakiva::LoopStage::HistoryFlush);
    if(!prakiva::recoveryActive()&&!prakiva::debugActive())prakiva::scheduler.step();
    prakiva::markLoopStage(prakiva::LoopStage::Scheduler);
    prakiva::recordControlDuration(esp_timer_get_time() - loopStart);
    if(!prakiva::recoveryActive())prakiva::serviceEndpointTransports();
    prakiva::handleWifiApi();
    prakiva::markLoopStage(prakiva::LoopStage::WifiApi);
    prakiva::updateNetworkMonitor();
    prakiva::markLoopStage(prakiva::LoopStage::NetworkMonitor);
    prakiva::processPendingControllerReboot();
    prakiva::markLoopStage(prakiva::LoopStage::Reboot);
    prakiva::updateIndicator();
    prakiva::markLoopStage(prakiva::LoopStage::Indicator);
    prakiva::pollOtaHealth();
    prakiva::markLoopStage(prakiva::LoopStage::OtaHealth);
    delay(2);
    prakiva::markLoopStage(prakiva::LoopStage::Yield);
    prakiva::printSystemDiagnosticsPeriodically();
    prakiva::markLoopStage(prakiva::LoopStage::Diagnostics);
    prakiva::recordLoopDuration(esp_timer_get_time() - loopStart);
}
