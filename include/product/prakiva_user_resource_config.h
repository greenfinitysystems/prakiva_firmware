#pragma once
#include <ArduinoJson.h>
#include <Arduino.h>
#include "product/prakiva_resource_registry.h"
#include "components/core/prakiva_component_registry.h"
namespace prakiva {
// Declaration-only contract; no endpoint is invoked by validation.
bool validateUserResourceCapabilities(JsonVariantConst capabilities, size_t productCount);
bool validateUserResourceConfiguration(JsonObjectConst configuration, JsonVariantConst capabilities,
    const ResourceRegistry &resources, const ComponentRegistry &components, String &error, JsonArrayConst proposedComponents = JsonArrayConst());
}
