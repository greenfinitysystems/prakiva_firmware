#pragma once
#include "core/prakiva_psram_allocator.h"

#include <Arduino.h>
#include <ArduinoJson.h>

namespace prakiva
{
// Boot-owned declarations. Native hardware directions remain unchanged.
// User endpoint declarations are activated only at boot.
constexpr size_t MAX_RESOURCE_INSTANCES = 32;

class ResourceRegistry
{
public:
    ResourceRegistry() = default;
    ResourceRegistry(const ResourceRegistry &) = delete;
    ResourceRegistry &operator=(const ResourceRegistry &) = delete;

    // Load an owned copy of product declarations before binding drivers.
    // On failure the registry is empty. No hardware is initialized here.
    bool initialize(JsonArrayConst declarations);
    // Append validated user declarations atomically; product entries survive failure.
    bool registerUserResources(JsonObjectConst declarations);
    size_t productCount() const { return _productCount; }
    size_t userCount() const { return instanceCount() - _productCount; }
    bool isProductResource(const char *id) const;
    JsonObjectConst find(const char *id) const;
    JsonObjectConst at(size_t index) const;
    size_t instanceCount() const;

private:
    JsonDocument _declarations{prakiva::psramJsonAllocator()};
    size_t _productCount = 0;
};
} // namespace prakiva
