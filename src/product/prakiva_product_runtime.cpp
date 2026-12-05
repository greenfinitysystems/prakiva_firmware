#include "core/prakiva_psram_allocator.h"
#include "core/prakiva_boot_log.h"
#include "core/prakiva_json.h"
#include "product/prakiva_product_runtime.h"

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
ProductProjectionSet runtimeProjections;
bool runtimeStarted = false;
bool runtimeReady = false;
bool componentsReady = false;
CapabilityResolver runtimeCapabilityResolver;
bool capabilityResolverReady = false;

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

    // Processing validates the immutable source, creates the component instances,
    // and builds projections in RAM. It is deliberately done on every boot:
    // persisted projections are cache artefacts, never the authority for runtime
    // component construction.
    ProductProjectionSet generated;
    const ProductSpecResult processed = processProductSpecification(
        PRAKIVA_AQUARIUM_PRODUCT_SPEC,
        runtimeRegistry,
        generated.capabilitiesJson,
        generated.runtimeManifestJson,
        generated.configurationSchemaJson,
        generated.metadataJson);

    if (!processed.success)
    {
        Serial.printf("[PRODUCT RUNTIME] ERROR: specification processing failed (code=%u)\n",
                      static_cast<unsigned>(processed.error));
        return false;
    }

    const uint32_t checksum =
        calculateProductSpecificationChecksum(PRAKIVA_AQUARIUM_PRODUCT_SPEC);
    if (checksum == 0)
    {
        Serial.println("[PRODUCT RUNTIME] ERROR: invalid specification checksum");
        return false;
    }

    ProductProjectionState projectionState;
    if (isStorageReady() &&
        loadPersistedProductProjections(checksum, runtimeProjections, projectionState))
    {
        Serial.printf("[PRODUCT RUNTIME] Loaded persisted projections: generation=%lu checksum=%08lx\n",
                      static_cast<unsigned long>(projectionState.generation),
                      static_cast<unsigned long>(projectionState.specificationChecksum));
    }
    else
    {
        runtimeProjections = generated;
        if (!isStorageReady())
        {
            Serial.println("[PRODUCT RUNTIME] WARNING: LittleFS unavailable; using generated in-memory projections");
        }
        else if (persistProductProjections(checksum, generated, projectionState))
        {
            runtimeProjections = generated;
            Serial.printf("[PRODUCT RUNTIME] Generated and committed projections: generation=%lu checksum=%08lx\n",
                          static_cast<unsigned long>(projectionState.generation),
                          static_cast<unsigned long>(projectionState.specificationChecksum));
        }
        else
        {
            // Persistence is a cache optimisation. A valid compiled-in spec and
            // generated in-memory views are sufficient to run this boot.
            Serial.println("[PRODUCT RUNTIME] WARNING: projection persistence failed; using generated in-memory projections");
        }
    }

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

    // Restore controller-owned virtual sensor parameters before component
    // initialization. Missing configuration means Product Specification defaults.
    String savedConfigurationJson;
    uint32_t savedConfigurationTimestamp = 0;
    String configurationErrorCode, configurationErrorMessage;
    if (isStorageReady() &&
        !loadConfigurationJson(savedConfigurationJson, savedConfigurationTimestamp,
                               configurationErrorCode, configurationErrorMessage))
    {
        if (configurationErrorCode != "CONFIGURATION_NOT_FOUND")
            bootLogWarning("saved_configuration", String("Unable to load saved configuration: ") + configurationErrorCode);
        if (configurationErrorCode != "CONFIGURATION_NOT_FOUND")
            Serial.printf("[PRODUCT RUNTIME] WARNING: saved configuration unavailable (%s); using defaults\\n",
                          configurationErrorCode.c_str());
        savedConfigurationJson = "{}";
    }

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

// Validate optional channel-level method selections against both capability
// declarations and the driver currently bound by the product manifest.
static bool validateChannelActuationSelections(
    JsonObjectConst configuration, String &errorMessage)
{
    JsonVariantConst selectionsValue = configuration["actuator_channels"];
    if (selectionsValue.isUnbound() || selectionsValue.isNull())
        return true; // Existing persisted configurations remain valid.
    if (!selectionsValue.is<JsonObjectConst>()) {
        errorMessage = "actuator_channels must be an object";
        return false;
    }

    JsonDocument capabilities{prakiva::psramJsonAllocator()};
    if (deserializeJson(capabilities, runtimeProjections.capabilitiesJson)) {
        errorMessage = "Invalid capability projection";
        return false;
    }

    JsonArrayConst declared = capabilities["capabilities"].as<JsonArrayConst>();
    if (declared.isNull()) {
        errorMessage = "Capability projection has no capabilities";
        return false;
    }

    JsonDocument manifestDoc{prakiva::psramJsonAllocator()};
    if (deserializeJson(manifestDoc, runtimeProjections.runtimeManifestJson)) {
        errorMessage = "Invalid runtime manifest";
        return false;
    }
    JsonArrayConst mappings = manifestDoc["mappings"].as<JsonArrayConst>();
    JsonArrayConst components = manifestDoc["components"].as<JsonArrayConst>();
    if (mappings.isNull() || components.isNull()) {
        errorMessage = "Runtime manifest missing component mappings";
        return false;
    }

    for (JsonPairConst selection : selectionsValue.as<JsonObjectConst>()) {
        const String capabilityId = selection.key().c_str();
        if (!selection.value().is<JsonObjectConst>()) {
            errorMessage = "Actuator channel selections must be objects: " + capabilityId;
            return false;
        }
        JsonObjectConst channels = selection.value().as<JsonObjectConst>();
        for (JsonPairConst channelSelection : channels) {
            const String channelId = channelSelection.key().c_str();
            JsonObjectConst settings = channelSelection.value().as<JsonObjectConst>();
            if (settings.isNull()) {
                errorMessage = "Actuator channel setting must be an object: " + capabilityId + "." + channelId;
                return false;
            }
            for (JsonPairConst field : settings) {
                if (String(field.key().c_str()) != "selected_actuation_method") {
                    errorMessage = "Unknown actuator channel setting: " + String(field.key().c_str());
                    return false;
                }
            }
            JsonVariantConst selectedValue = settings["selected_actuation_method"];
            if (!selectedValue.is<const char *>()) {
                errorMessage = "Missing selected_actuation_method: " + capabilityId + "." + channelId;
                return false;
            }
            const String selected = selectedValue.as<String>();
            bool foundChannel = false;
            bool supported = false;
            for (JsonVariantConst capability : declared) {
                if (String(capability["id"] | "") != capabilityId ||
                    String(capability["kind"] | "") != "actuator")
                    continue;
                for (JsonVariantConst channel : capability["channels"].as<JsonArrayConst>()) {
                    if (String(channel["id"] | "") != channelId) continue;
                    foundChannel = true;
                    for (JsonVariantConst method : channel["supportedActuationMethods"].as<JsonArrayConst>())
                        if (method.as<String>() == selected) supported = true;
                }
            }
            if (!foundChannel || !supported) {
                errorMessage = "Unsupported actuation method or channel: " + capabilityId + "." + channelId;
                return false;
            }
            // The advertised choice must also be executable by the bound
            // driver. Do not infer a delivery method from a component name.
            String componentId;
            for (JsonVariantConst mapping : mappings) {
                if (String(mapping["capability_id"] | "") == capabilityId &&
                    String(mapping["channel_id"] | "") == channelId) {
                    componentId = String(mapping["component_id"] | "");
                    break;
                }
            }
            String driverType;
            for (JsonVariantConst component : components) {
                if (String(component["id"] | "") == componentId) {
                    driverType = String(component["driver"] | "");
                    break;
                }
            }
            const bool httpDriver = driverType == "RemoteHttpActuatorDriver";
            const bool compatible = !componentId.isEmpty() && !driverType.isEmpty() &&
                (httpDriver ? (selected == "http-get" || selected == "http-post")
                            : selected == "local");
            if (!compatible) {
                errorMessage = "Actuation method incompatible with bound driver: " +
                    capabilityId + "." + channelId;
                return false;
            }
        }
    }
    return true;
}

bool validateProductConfiguration(JsonObjectConst configuration, String &errorMessage, String *errorCode)
{
    if (!runtimeReady || !componentsReady)
    {
        errorMessage = "The product runtime is not ready.";
        if (errorCode) *errorCode = "PRODUCT_RUNTIME_NOT_READY";
        return false;
    }
    JsonDocument resourceCapabilities{prakiva::psramJsonAllocator()};
    if (deserializeJson(resourceCapabilities, runtimeProjections.capabilitiesJson) ||
        !validateUserResourceConfiguration(configuration, resourceCapabilities["user_resource_capabilities"],
            runtimeResources, runtimeRegistry, errorMessage))
    {
        if (errorMessage.isEmpty()) errorMessage = "Invalid resource capability projection.";
        if (errorCode) *errorCode = "INVALID_USER_RESOURCE_CONFIGURATION";
        return false;
    }
    if (!validateChannelActuationSelections(configuration, errorMessage))
    {
        if (errorCode) *errorCode = "INVALID_ACTUATOR_CONFIGURATION";
        return false;
    }
    if (!validateRemoteActuatorConfiguration(runtimeProjections.runtimeManifestJson,
            runtimeRegistry, configuration, errorMessage))
    {
        if (errorCode) *errorCode = "INVALID_ACTUATOR_CONFIGURATION";
        return false;
    }
    if (!validateVirtualSensorConfiguration(runtimeProjections.runtimeManifestJson,
            runtimeRegistry, configuration, errorMessage))
    {
        if (errorCode) *errorCode = "INVALID_VIRTUAL_SENSOR_CONFIGURATION";
        return false;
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
    return applyRemoteActuatorConfiguration(runtimeProjections.runtimeManifestJson,
            runtimeRegistry, configuration, errorMessage) &&
        applyVirtualSensorConfiguration(runtimeProjections.runtimeManifestJson,
            runtimeRegistry, configuration, errorMessage);
}

} // namespace prakiva
