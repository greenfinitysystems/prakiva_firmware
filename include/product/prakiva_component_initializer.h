#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>

#include "components/core/prakiva_component_registry.h"
#include "product/prakiva_resource_registry.h"

namespace prakiva
{

enum class ProductComponentInitializationError : uint8_t
{
    None = 0,
    InvalidRuntimeManifest,
    ComponentCountMismatch,
    ComponentNotFound,
    InvalidComponentDeclaration,
    SensorInterfaceMismatch,
    ReservedLegacySensorInterfaceCode,
    ActuatorInterfaceMismatch,
    ComponentBeginFailed
};

struct ProductComponentInitializationResult
{
    bool success = false;
    ProductComponentInitializationError error = ProductComponentInitializationError::None;
    String componentId;
    size_t initializedCount = 0;
};

// Binds product resources and initializes drivers in declaration order.
// Procedure dependencies/ownership are managed exclusively by the procedure runtime.
ProductComponentInitializationResult initializeProductComponents(
    JsonObjectConst manifest,
    ComponentRegistry &registry,
    const ResourceRegistry &resources,
    const String &configurationJson = String());

// Validate remote actuator bindings against the product manifest.
bool validateRemoteActuatorConfiguration(JsonObjectConst manifest,
    ComponentRegistry &registry, JsonObjectConst configuration, String &errorMessage);


} // namespace prakiva
