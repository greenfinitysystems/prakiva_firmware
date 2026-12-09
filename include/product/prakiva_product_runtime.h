#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>

#include "components/core/prakiva_component_registry.h"
#include "product/prakiva_product_definition.h"
#include "product/prakiva_resource_registry.h"
#include "product/prakiva_capability_resolver.h"

namespace prakiva
{

// Boot-time owner of the active product's component instances and projections.
// The registry and projection set remain alive for the lifetime of the firmware.
bool beginProductRuntime();

ComponentRegistry &productComponentRegistry();
const ResourceRegistry &productResourceRegistry();
const ProductDefinition &activeProductDefinition();
bool productRuntimeReady();
bool productComponentsReady();
CapabilityResolver &productCapabilityResolver();
bool productCapabilityResolverReady();

// Validate proposed declarations before persistence; apply live settings or
// mark boot-owned topology pending without scheduling a reboot.
bool validateProductConfiguration(JsonObjectConst configuration, String &errorMessage, String *errorCode = nullptr);
bool configurationRequiresReboot(JsonObjectConst configuration);
bool pendingConfigurationReboot();
bool applyProductConfiguration(JsonObjectConst configuration, String &errorMessage);
bool prepareProductConfiguration(JsonObjectConst configuration, String &errorMessage, String *errorCode = nullptr);
void discardPreparedProductConfiguration();
uint32_t activeConfigurationRevision();
void markConfigurationStartupHealthy(bool healthy);
const char *configurationActivationState();

} // namespace prakiva
