#include "core/prakiva_recovery.h"
#include "transports/prakiva_transport_contract.h"
#include "core/prakiva_build_manifest.h"
#include "core/prakiva_boot_log.h"
#include "core/prakiva_indicator.h"
#include "core/prakiva_storage.h"
#include "core/prakiva_identity.h"
#include "core/prakiva_log.h"
#include "core/prakiva_psram_allocator.h"
#include "components/core/prakiva_actuator_driver.h"
#include "product/prakiva_product_runtime.h"
#include <cstring>
namespace prakiva {
namespace {bool active=false;String failedLayer,failedStage,detail;}
bool recoveryActive(){return active;}
void enterConfigurationRecovery(const char *layer,const char *stage,const String &reason){
    if(active)return;
    active=true;failedLayer=layer;failedStage=stage;detail=reason.substring(0,512);
    // Only initialized physical outputs are touched. Never dispatch an external action.
    auto &registry=productComponentRegistry();const auto product=activeProductDefinition().document.as<JsonObjectConst>();
    for(JsonObjectConst c:product["components"].as<JsonArrayConst>())if(c["component_type"]=="physical_actuator"){
        auto *component=registry.find(c["id"]|"");auto *driver=component?component->asActuatorDriver():nullptr;
        if(driver&&registry.getStatus(c["id"]|"")==ComponentStatus::Ready)driver->setSafeState();
    }
    setIndicatorFault(failedLayer=="storage"?IndicatorFault::StorageInitialization:IndicatorFault::AutomationConfiguration);
    bootLogFailure("recovery",failedLayer+" / "+failedStage+": "+detail);
    PRAKIVA_LOGE("RECOVERY","Automation stopped: layer=%s stage=%s; repair through owner HTTP API",failedLayer.c_str(),failedStage.c_str());
}
void appendRecoveryStatus(JsonObject data){
    data["contract_version"]=1;data["device_id"]=getDeviceId();data["active"]=active;
    data["layer"]=failedLayer;data["stage"]=failedStage;data["message"]=detail;
    data["automation_stopped"]=active;data["configuration_revision"]=configurationRevision();
    data["user_configuration_bypassed"]=configurationBypassed();
    data["can_clear_user_configuration"]=active&&isStorageReady()&&savedConfigurationPresent();
    data["can_bypass_once"]=active&&isStorageReady()&&savedConfigurationPresent();
    data["embedded_product_requires_firmware"]=failedLayer=="product";
    data["archive_present"]=recoveryArchivePresent();data["saved_configuration_present"]=savedConfigurationPresent();
    JsonDocument build{psramJsonAllocator()};if(!deserializeJson(build,BUILD_MANIFEST))data["build"].set(build);
}
bool recoveryOperationAllowed(const String &operation){
    if(!active)return true;
    // Recovery is intentionally an allow-list: new commands cannot accidentally run automation.
    for(const char *op:{"get_recovery_status","export_recovery_configuration","repair_configuration",
        "get_device_info","get_setup_status","claim_controller","authenticate_owner","get_authentication_result",
        "validate_session","logout","change_owner_password","reset_controller","get_system_diagnostics","get_last_boot_log",
        "get_alerts","acknowledge_alerts","get_wifi_status","set_wifi_config","get_time_status","get_timestamp",
        "sync_time_phone","sync_time_ntp","set_schedule_offset","get_system_timing","get_network_monitor",
        "reboot_controller","get_ota_status","begin_ota","finish_ota","commit_ota","abort_ota"})if(operation==op)return true;
    return false;
}
bool validateCompiledConfiguration(JsonObjectConst configuration,String &error){
    std::string message;
    const bool valid=validateCompiledEndpointTransports(configuration,message);
    if(!valid)error=message.c_str();return valid;
}
}
