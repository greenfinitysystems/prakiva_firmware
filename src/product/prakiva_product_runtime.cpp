#include "transports/prakiva_transport_contract.h"
#include "core/prakiva_recovery.h"
#include "core/prakiva_log.h"
#include "scripting/prakiva_procedures.h"
#include "product/prakiva_channel_contract.h"
#include "core/prakiva_psram_allocator.h"
#include "product/prakiva_endpoint_contract.h"
#include "product/prakiva_policy_contract.h"
#include "product/prakiva_resource_manager.h"
#include "scripting/prakiva_functions.h"
#include "product/prakiva_user_components.h"
#include "core/prakiva_boot_log.h"
#include "core/prakiva_json.h"
#include "scheduler/prakiva_scheduler.h"
#include "product/prakiva_product_runtime.h"

#include "components/core/prakiva_actuator_driver.h"
#include "components/drivers/prakiva_driver_registration.h"
#include "product/prakiva_product_specification.h"
#include "product/prakiva_product_spec_processor.h"
#include "product/prakiva_component_initializer.h"
#include "core/prakiva_storage.h"
#include "product/prakiva_user_resource_config.h"
#include <ArduinoJson.h>

namespace prakiva
{
namespace
{
ComponentRegistry runtimeRegistry;
ResourceRegistry runtimeResources;
ProductDefinition runtimeProduct;
bool runtimeStarted = false;
bool runtimeReady = false;
bool componentsReady = false;
CapabilityResolver runtimeCapabilityResolver;
bool capabilityResolverReady = false;
JsonDocument bootTopology{psramJsonAllocator()};
bool rebootPending=false;
uint32_t activeRevision=0;
bool activationHealthy=false;

} // namespace

bool beginProductRuntime()
{
    if (runtimeStarted)
        return runtimeReady;
    runtimeStarted = true;


    if (!registerPlatformDrivers(runtimeRegistry))
    {
        enterConfigurationRecovery("product","driver_registration","Compiled driver or native procedure registration failed");
        PRAKIVA_LOGE("PRODUCT", "driver factory registration failed");
        return false;
    }
    PRAKIVA_LOGD("PRODUCT", "Registered %u driver factories",
                  static_cast<unsigned>(runtimeRegistry.factoryCount()));

    // Topology is boot-owned. Compose only declared user components; empty legacy
    // slots never enter the registry. Existing IDs survive configuration migration.
    String savedConfigurationJson, configurationErrorCode, configurationErrorMessage;
    uint32_t savedConfigurationTimestamp=0;
    if(!isStorageReady()){enterConfigurationRecovery("storage","mount","Configuration storage unavailable; no automatic format performed");return false;}
    if(!loadConfigurationJson(savedConfigurationJson,savedConfigurationTimestamp,configurationErrorCode,configurationErrorMessage)) {
        if(configurationErrorCode!="CONFIGURATION_NOT_FOUND") {
            enterConfigurationRecovery("user_configuration","read",configurationErrorMessage);return false;
        }
        savedConfigurationJson="{}";
    }
    JsonDocument savedTopology{psramJsonAllocator()}, composed{psramJsonAllocator()};String compositionError;
    const DeserializationError topologyParse=parseConfigurationJson(savedTopology,savedConfigurationJson);
    if(topologyParse || !savedTopology.is<JsonObject>()) {
        compositionError=topologyParse?topologyParse.c_str():"Configuration must be an object";
        PRAKIVA_LOGE("PRODUCT", "saved configuration parse failed: %s (bytes=%u, nesting_limit=%u)",compositionError.c_str(),static_cast<unsigned>(savedConfigurationJson.length()),JSON_NESTING_LIMIT);
        bootLogFailure("user_components",compositionError);enterConfigurationRecovery("user_configuration","composition",compositionError);return false;
    }
    if(!validateCompiledConfiguration(savedTopology.as<JsonObjectConst>(),compositionError)){
        enterConfigurationRecovery("user_configuration","build_capabilities",compositionError);return false;
    }
    if(!prepareUserComponentSpecification(savedTopology.as<JsonObjectConst>(),composed,compositionError)) {
        PRAKIVA_LOGE("PRODUCT", "user component composition failed: %s",compositionError.c_str());
        bootLogFailure("user_components",compositionError);enterConfigurationRecovery("user_configuration","composition",compositionError);return false;
    }
    const ProductSpecResult processed=processProductSpecification(composed,runtimeRegistry,
        runtimeProduct.document);
    if(!processed.success){
        PRAKIVA_LOGE("PRODUCT", "specification processing failed (code=%u, components_created=%u)",static_cast<unsigned>(processed.error),static_cast<unsigned>(processed.componentsCreated));
        bootLogFailure("components","Component specification processing failed");enterConfigurationRecovery("configuration","product_specification",String("Specification rejected, code=")+String(static_cast<unsigned>(processed.error)));return false;
    }
    for(const char *key:{"user_sensors","user_actuators","remote_actuators","user_resources"})bootTopology[key].set(savedTopology[key]);
    for(size_t index=0;index<endpointTransportContractCount();++index){const auto &transport=endpointTransportContractAt(index);if(*transport.configurationKey)bootTopology[transport.configurationKey].set(savedTopology[transport.configurationKey]);}
    // The validated composed document now belongs to the immutable PSRAM product owner.
    savedTopology.clear();composed.clear();

    // Register product resources before binding any consuming driver.
    // The registry owns its declarations independently of the parsed manifest.
    {
        const auto manifest=runtimeProduct.document.as<JsonObjectConst>();
        if (
            !runtimeResources.initialize(manifest["resources"].as<JsonArrayConst>()))
        {
            PRAKIVA_LOGE("PRODUCT", "resource registry initialization failed");
            bootLogFailure("resources", "Resource registry initialization failed");
            enterConfigurationRecovery("product","resources","Product resource registry rejected its declarations");
            return false;
        }
    }
    PRAKIVA_LOGD("PRODUCT", "Registered %u product resources",
                  static_cast<unsigned>(runtimeResources.instanceCount()));

    // User resources are boot-owned, like product resources. A rejected saved
    // declaration set must not prevent existing hardware from initializing.
    {
        JsonDocument saved{prakiva::psramJsonAllocator()};
        const auto capabilities=runtimeProduct.document.as<JsonObjectConst>();
        String resourceError;
        if (savedConfigurationJson.isEmpty()) savedConfigurationJson = "{}";
        const bool parsed = !deserializeJson(saved, savedConfigurationJson, DeserializationOption::NestingLimit(JSON_NESTING_LIMIT)) &&
            saved.is<JsonObject>();
        if (!parsed || !validateUserResourceConfiguration(saved.as<JsonObjectConst>(),
                capabilities["user_resource_capabilities"], runtimeResources,
                runtimeRegistry, resourceError) ||
            !runtimeResources.registerUserResources(saved["user_resources"].as<JsonObjectConst>()))
        {
            if (resourceError.isEmpty()) resourceError = "Unable to load user resource declarations";
            bootLogWarning("user_resources", resourceError);
            PRAKIVA_LOGW("RESOURCES", "%s; user resources inactive", resourceError.c_str());
            enterConfigurationRecovery("user_configuration","endpoints",resourceError);return false;
        }
    }
    PRAKIVA_LOGD("PRODUCT", "Registered %u user resources",
                  static_cast<unsigned>(runtimeResources.userCount()));
#if PRAKIVA_LOG_LEVEL >= 4
    for (size_t i = runtimeResources.productCount(); i < runtimeResources.instanceCount(); ++i)
    {
        JsonObjectConst resource = runtimeResources.at(i);
        PRAKIVA_LOGD("RESOURCES", "%s | %s | %s",
                      resource["id"] | "", resource["direction"] | "", resource["protocol"] | "");
    }
#endif
    PRAKIVA_LOGD("RESOURCES", "Ready: total=%u",
                  static_cast<unsigned>(runtimeResources.instanceCount()));

    const ProductComponentInitializationResult initialization =
        initializeProductComponents(runtimeProduct.document.as<JsonObjectConst>(), runtimeRegistry,
                                    runtimeResources, savedConfigurationJson);
    componentsReady = initialization.success;
    if (!componentsReady)
    {
        bootLogFailure("components", String("Component initialization failed: ") + initialization.componentId + " code=" + String(static_cast<unsigned>(initialization.error)));
        PRAKIVA_LOGE("PRODUCT", "component initialization failed (code=%u component=%s initialized=%u)",
                      static_cast<unsigned>(initialization.error),
                      initialization.componentId.c_str(),
                      static_cast<unsigned>(initialization.initializedCount));
    }

    if(!componentsReady){
        bool user=false;for(JsonObjectConst c:runtimeProduct.document["components"].as<JsonArrayConst>())if(c["id"]==initialization.componentId)user=c["user_defined"]|false;
        enterConfigurationRecovery(user?"user_configuration":"product","component_initialization",String("Component ")+initialization.componentId+" rejected its configuration or failed initialization; code="+String(static_cast<unsigned>(initialization.error)));return false;
    }
    capabilityResolverReady = runtimeCapabilityResolver.initialize(
        runtimeProduct,
        runtimeRegistry);

    if (capabilityResolverReady)
    {
        PRAKIVA_LOGI("PRODUCT", "Capability resolver ready: channels=%u mapped=%u",
                      static_cast<unsigned>(runtimeCapabilityResolver.channelCount()),
                      static_cast<unsigned>(runtimeCapabilityResolver.mappedChannelCount()));
    }
    else
    {
        PRAKIVA_LOGE("PRODUCT", "capability resolver initialization failed");
        bootLogWarning("capability_resolver", "Capability resolver initialization failed");
        enterConfigurationRecovery("configuration","capability_resolver","Channel bindings could not be resolved");return false;
    }

    runtimeReady = true;
    PRAKIVA_LOGI("PRODUCT", "Ready: product=%s components=%u",
                  processed.productId.c_str(),
                  static_cast<unsigned>(runtimeRegistry.instanceCount()));
    return true;
}

ComponentRegistry &productComponentRegistry()
{
    return runtimeRegistry;
}

const ResourceRegistry &productResourceRegistry()
{
    return runtimeResources;
}

const ProductDefinition &activeProductDefinition()
{
    return runtimeProduct;
}

bool productRuntimeReady()
{
    return runtimeReady;
}

bool productComponentsReady()
{
    return componentsReady;
}

CapabilityResolver &productCapabilityResolver()
{
    return runtimeCapabilityResolver;
}

bool productCapabilityResolverReady()
{
    return capabilityResolverReady;
}

bool validateProductConfiguration(JsonObjectConst configuration, String &errorMessage, String *errorCode)
{
    if (!runtimeReady || !componentsReady)
    {
        errorMessage = "The product runtime is not ready.";
        if (errorCode) *errorCode = "PRODUCT_RUNTIME_NOT_READY";
        return false;
    }
    if(!validateCompiledConfiguration(configuration,errorMessage)){if(errorCode)*errorCode="FEATURE_NOT_COMPILED";return false;}
    const auto published=runtimeProduct.document.as<JsonObjectConst>();
    std::string fixedError;
    if(!validateFixedSensorSources(configuration,published["components"],fixedError)){errorMessage=fixedError.c_str();if(errorCode)*errorCode="FIXED_SENSOR_SOURCE";return false;}
    JsonDocument candidate{psramJsonAllocator()};
    if(!prepareUserComponentSpecification(configuration,candidate,errorMessage)) {
        if(errorCode)*errorCode="INVALID_USER_COMPONENT_CONFIGURATION";
        return false;
    }
    if (!validateUserResourceConfiguration(configuration,candidate["user_resource_capabilities"],
            runtimeResources,runtimeRegistry,errorMessage,candidate["components"])) {
        if(errorCode)*errorCode="INVALID_USER_RESOURCE_CONFIGURATION";
        return false;
    }
    if (!configuration["actuator_channels"].isUnbound())
    {
        errorMessage = "Obsolete actuator_channels setting";
        if (errorCode) *errorCode = "INVALID_ACTUATOR_CONFIGURATION";
        return false;
    }
    if (!validateRemoteActuatorConfiguration(candidate.as<JsonObjectConst>(),
            runtimeRegistry, configuration, errorMessage))
    {
        if (errorCode) *errorCode = "INVALID_ACTUATOR_CONFIGURATION";
        return false;
    }
    if (!validateFunctionConfiguration(configuration,errorMessage)) {
        if(errorCode) *errorCode="INVALID_FUNCTION_CONFIGURATION";
        return false;
    }
    std::string endpointError;
    if(!validateEndpointPolicies(configuration,candidate["capabilities"],endpointError)) {
        errorMessage=endpointError.c_str();if(errorCode)*errorCode="INVALID_ENDPOINT_POLICY";return false;
    }
    if(!validateCurveDeclarations(configuration,candidate["capabilities"],endpointError)){errorMessage=endpointError.c_str();if(errorCode)*errorCode="INVALID_CURVE_CONFIGURATION";return false;}
    return true;
}

bool configurationRequiresReboot(JsonObjectConst configuration) {
    return userTopologyChanged(configuration,bootTopology.as<JsonObjectConst>());
}
bool pendingConfigurationReboot(){return rebootPending;}
uint32_t activeConfigurationRevision(){return activeRevision;}
void markConfigurationStartupHealthy(bool healthy){activationHealthy=healthy;activeRevision=healthy?configurationRevision():0;}
const char *configurationActivationState(){return !activationHealthy?"startup_failed":rebootPending?"pending_reboot":"active";}
void discardPreparedProductConfiguration(){discardPreparedProcedures();discardPreparedFunctions();scheduler.discardPreparedPolicies();}
bool prepareProductConfiguration(JsonObjectConst configuration,String &errorMessage,String *errorCode) {
    if(proceduresBusy()){errorMessage="Cancel running procedures before applying configuration";if(errorCode)*errorCode="PROCEDURE_BUSY";return false;}
    discardPreparedProductConfiguration();
    if(configurationRecordBytes(configuration,UINT32_MAX,configurationRevision()+1)>MAX_CONFIGURATION_RECORD_BYTES){errorMessage="Configuration exceeds the 48 KiB storage budget, including JSON and record metadata";if(errorCode)*errorCode="CONFIGURATION_TOO_LARGE";return false;}
    if(!validateProductConfiguration(configuration,errorMessage,errorCode))return false;
    if(!prepareProcedures(configuration,errorMessage)){if(errorCode)*errorCode="INVALID_PROCEDURE_CONFIGURATION";return false;}
    if(configurationRequiresReboot(configuration)){discardPreparedProcedures();return true;}
    if(!dataAcquisitionReady()){errorMessage="Acquisition is unavailable; inspect startup diagnostics before applying";if(errorCode)*errorCode="ACQUISITION_NOT_READY";return false;}
    if(!scheduler.ready()){errorMessage="Scheduler is unavailable; inspect startup diagnostics before applying";if(errorCode)*errorCode="SCHEDULER_NOT_READY";return false;}
    if(!prepareFunctionConfiguration(configuration,errorMessage)||!scheduler.preparePolicies(configuration,errorMessage)) {
        discardPreparedProductConfiguration();if(errorCode)*errorCode="CONFIGURATION_PREPARATION_FAILED";return false;
    }
    return true;
}
bool applyProductConfiguration(JsonObjectConst configuration, String &errorMessage)
{
    if (!runtimeReady || !componentsReady)
    {
        errorMessage = "The product runtime is not ready.";
        return false;
    }
    resourceManager.retireIncoming(configuration);
    // A removed or rebound OUT destination must not keep accepting old policy
    // commands while its old worker remains resident until reboot.
    for(size_t i=0;i<runtimeRegistry.instanceCount();++i) {
        const char *id=runtimeRegistry.componentIdAt(i);
        if(bootTopology["user_actuators"][id].isUnbound()||bootTopology["user_actuators"][id]["value_type"]=="trigger")continue;
        auto *component=runtimeRegistry.find(id);auto *driver=component?component->asActuatorDriver():nullptr;
        const bool retiring=userActuatorRetiring(id,configuration,bootTopology.as<JsonObjectConst>());
        if(driver){
            driver->retire(retiring);
            if(retiring&&!bootTopology["user_actuators"][id]["hardware"].isUnbound())driver->setSafeState();
        }
    }
    rebootPending=configurationRequiresReboot(configuration);
    if(rebootPending)return true; // Keep a coherent active image until the explicit reboot.
    commitPreparedProcedures();
    commitPreparedFunctions();
    scheduler.commitPreparedPolicies();
    activeRevision=configurationRevision();
    activationHealthy=true;
    return true;
}

} // namespace prakiva
