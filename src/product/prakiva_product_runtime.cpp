#include "core/prakiva_psram_allocator.h"
#include "scripting/prakiva_functions.h"
#include "product/prakiva_user_components.h"
#include "core/prakiva_boot_log.h"
#include "core/prakiva_json.h"
#include "product/prakiva_product_runtime.h"

#include "components/drivers/prakiva_driver_registration.h"
#include "components/drivers/prakiva_remote_http_actuator_driver.h"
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
ProductProjectionSet runtimeProjections;
bool runtimeStarted = false;
bool runtimeReady = false;
bool componentsReady = false;
CapabilityResolver runtimeCapabilityResolver;
bool capabilityResolverReady = false;
JsonDocument bootTopology{psramJsonAllocator()};
bool rebootPending=false;

} // namespace

bool beginProductRuntime()
{
    if (runtimeStarted)
        return runtimeReady;
    runtimeStarted = true;

    Serial.println();
    Serial.println("=== Product Runtime Initialization ===");

    if (!registerPlatformDrivers(runtimeRegistry))
    {
        Serial.println("[PRODUCT RUNTIME] ERROR: driver factory registration failed");
        return false;
    }
    Serial.printf("[PRODUCT RUNTIME] Registered %u driver factories\n",
                  static_cast<unsigned>(runtimeRegistry.factoryCount()));

    // Topology is boot-owned. Compose only declared user components; empty legacy
    // slots never enter the registry. Existing IDs survive configuration migration.
    String savedConfigurationJson, configurationErrorCode, configurationErrorMessage;
    uint32_t savedConfigurationTimestamp=0;
    if(!isStorageReady() || !loadConfigurationJson(savedConfigurationJson,savedConfigurationTimestamp,configurationErrorCode,configurationErrorMessage)) {
        if(configurationErrorCode!="CONFIGURATION_NOT_FOUND" && !configurationErrorCode.isEmpty()) {
            bootLogWarning("saved_configuration",configurationErrorMessage);
            Serial.printf("[PRODUCT RUNTIME] Saved configuration unavailable: %s | %s\n",configurationErrorCode.c_str(),configurationErrorMessage.c_str());
        }
        savedConfigurationJson="{}";
    }
    JsonDocument savedTopology{psramJsonAllocator()}, composed{psramJsonAllocator()};String compositionError;
    const DeserializationError topologyParse=parseConfigurationJson(savedTopology,savedConfigurationJson);
    if(topologyParse || !savedTopology.is<JsonObject>()) {
        compositionError=topologyParse?topologyParse.c_str():"Configuration must be an object";
        Serial.printf("[PRODUCT RUNTIME] ERROR: saved configuration parse failed: %s (bytes=%u, nesting_limit=%u)\n",compositionError.c_str(),static_cast<unsigned>(savedConfigurationJson.length()),JSON_NESTING_LIMIT);
        bootLogFailure("user_components",compositionError);return false;
    }
    if(!prepareUserComponentSpecification(savedTopology.as<JsonObjectConst>(),composed,compositionError)) {
        Serial.printf("[PRODUCT RUNTIME] ERROR: user component composition failed: %s\n",compositionError.c_str());
        bootLogFailure("user_components",compositionError);return false;
    }
    String composedJson;serializeJson(composed,composedJson);
    const ProductSpecResult processed=processProductSpecification(composedJson.c_str(),runtimeRegistry,
        runtimeProjections.capabilitiesJson,runtimeProjections.runtimeManifestJson);
    if(!processed.success){
        Serial.printf("[PRODUCT RUNTIME] ERROR: specification processing failed (code=%u, components_created=%u)\n",static_cast<unsigned>(processed.error),static_cast<unsigned>(processed.componentsCreated));
        bootLogFailure("components","Component specification processing failed");return false;
    }
    for(const char *key:{"user_sensors","user_actuators","remote_actuators","user_resources"})bootTopology[key].set(savedTopology[key]);
    // Dynamic projections are generated from committed declarations every boot.
    // Never reload a static projection cache over this composition.
    savedTopology.clear();composed.clear();composedJson="";

    // Register product resources before binding any consuming driver.
    // The registry owns its declarations independently of the parsed manifest.
    {
        JsonDocument manifest{prakiva::psramJsonAllocator()};
        if (deserializeJson(manifest, runtimeProjections.runtimeManifestJson) ||
            !runtimeResources.initialize(manifest["resources"].as<JsonArrayConst>()))
        {
            Serial.println("[PRODUCT RUNTIME] ERROR: resource registry initialization failed");
            bootLogFailure("resources", "Resource registry initialization failed");
            return false;
        }
    }
    Serial.printf("[PRODUCT RUNTIME] Registered %u product resources\n",
                  static_cast<unsigned>(runtimeResources.instanceCount()));

    // User resources are boot-owned, like product resources. A rejected saved
    // declaration set must not prevent existing hardware from initializing.
    {
        JsonDocument saved{prakiva::psramJsonAllocator()}, capabilities{prakiva::psramJsonAllocator()};
        String resourceError;
        if (savedConfigurationJson.isEmpty()) savedConfigurationJson = "{}";
        const bool parsed = !deserializeJson(saved, savedConfigurationJson, DeserializationOption::NestingLimit(JSON_NESTING_LIMIT)) &&
            saved.is<JsonObject>() &&
            !deserializeJson(capabilities, runtimeProjections.capabilitiesJson);
        if (!parsed || !validateUserResourceConfiguration(saved.as<JsonObjectConst>(),
                capabilities["user_resource_capabilities"], runtimeResources,
                runtimeRegistry, resourceError) ||
            !runtimeResources.registerUserResources(saved["user_resources"].as<JsonObjectConst>()))
        {
            if (resourceError.isEmpty()) resourceError = "Unable to load user resource declarations";
            bootLogWarning("user_resources", resourceError);
            Serial.printf("[RESOURCE REGISTRY] WARNING: %s; user resources inactive\n", resourceError.c_str());
        }
    }
    Serial.printf("[PRODUCT RUNTIME] Registered %u user resources\n",
                  static_cast<unsigned>(runtimeResources.userCount()));
    for (size_t i = runtimeResources.productCount(); i < runtimeResources.instanceCount(); ++i)
    {
        JsonObjectConst resource = runtimeResources.at(i);
        Serial.printf("[RESOURCE REGISTRY] %s | %s | %s\n",
                      resource["id"] | "", resource["direction"] | "", resource["protocol"] | "");
    }
    Serial.printf("[RESOURCE REGISTRY] Ready: total=%u\n",
                  static_cast<unsigned>(runtimeResources.instanceCount()));

    const ProductComponentInitializationResult initialization =
        initializeProductComponents(runtimeProjections.runtimeManifestJson, runtimeRegistry,
                                    runtimeResources, savedConfigurationJson);
    componentsReady = initialization.success;
    if (!componentsReady)
    {
        bootLogFailure("components", String("Component initialization failed: ") + initialization.componentId + " code=" + String(static_cast<unsigned>(initialization.error)));
        Serial.printf("[PRODUCT RUNTIME] ERROR: component initialization failed (code=%u component=%s initialized=%u)\n",
                      static_cast<unsigned>(initialization.error),
                      initialization.componentId.c_str(),
                      static_cast<unsigned>(initialization.initializedCount));
    }

    capabilityResolverReady = runtimeCapabilityResolver.initialize(
        runtimeProjections.capabilitiesJson,
        runtimeProjections.runtimeManifestJson,
        runtimeRegistry);

    if (capabilityResolverReady)
    {
        Serial.printf("[PRODUCT RUNTIME] Capability resolver ready: channels=%u mapped=%u\n",
                      static_cast<unsigned>(runtimeCapabilityResolver.channelCount()),
                      static_cast<unsigned>(runtimeCapabilityResolver.mappedChannelCount()));
    }
    else
    {
        Serial.println("[PRODUCT RUNTIME] ERROR: capability resolver initialization failed");
        bootLogWarning("capability_resolver", "Capability resolver initialization failed");
    }

    runtimeReady = true;
    Serial.printf("[PRODUCT RUNTIME] Ready: product=%s components=%u\n",
                  processed.productId.c_str(),
                  static_cast<unsigned>(runtimeRegistry.instanceCount()));
    Serial.println("=== Product Runtime Initialization Complete ===");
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

const ProductProjectionSet &activeProductProjections()
{
    return runtimeProjections;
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
    JsonDocument candidateManifest{psramJsonAllocator()};
    candidateManifest["components"].set(candidate["components"]);
    String candidateManifestJson;serializeJson(candidateManifest,candidateManifestJson);
    if (!configuration["actuator_channels"].isUnbound())
    {
        errorMessage = "Obsolete actuator_channels setting";
        if (errorCode) *errorCode = "INVALID_ACTUATOR_CONFIGURATION";
        return false;
    }
    if (!validateRemoteActuatorConfiguration(candidateManifestJson,
            runtimeRegistry, configuration, errorMessage))
    {
        if (errorCode) *errorCode = "INVALID_ACTUATOR_CONFIGURATION";
        return false;
    }
    if (!validateFunctionConfiguration(configuration,errorMessage)) {
        if(errorCode) *errorCode="INVALID_FUNCTION_CONFIGURATION";
        return false;
    }
    return true;
}

bool configurationRequiresReboot(JsonObjectConst configuration) {
    return userTopologyChanged(configuration,bootTopology.as<JsonObjectConst>());
}
bool pendingConfigurationReboot(){return rebootPending;}
bool applyProductConfiguration(JsonObjectConst configuration, String &errorMessage)
{
    if (!runtimeReady || !componentsReady)
    {
        errorMessage = "The product runtime is not ready.";
        return false;
    }
    // A removed or rebound OUT destination must not keep accepting old policy
    // commands while its old worker remains resident until reboot.
    for(size_t i=0;i<runtimeRegistry.instanceCount();++i) {
        const char *id=runtimeRegistry.componentIdAt(i);
        if(bootTopology["user_actuators"][id].isUnbound())continue;
        auto *component=runtimeRegistry.find(id);auto *driver=component?component->asActuatorDriver():nullptr;
        if(driver)static_cast<RemoteHttpActuatorDriver *>(driver)->retire(userActuatorRetiring(id,configuration,bootTopology.as<JsonObjectConst>()));
    }
    rebootPending=configurationRequiresReboot(configuration);
    if(rebootPending)return true; // Keep a coherent active image until the explicit reboot.
    if(!applyFunctionConfiguration(configuration,errorMessage)) return false;
    return true;
}

} // namespace prakiva
