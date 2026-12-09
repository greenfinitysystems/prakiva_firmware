#include "core/prakiva_psram_allocator.h"
#include <ArduinoJson.h>

#include "product/prakiva_capability_resolver.h"
#include "product/prakiva_product_definition.h"
#include <cstring>

namespace prakiva
{

bool CapabilityResolver::initialize(
    const ProductDefinition &definition,
    ComponentRegistry &registry)
{
    _count = 0;
    _mappedCount = 0;
    _ready = false;

    const auto product=definition.document.as<JsonObjectConst>();
    JsonArrayConst capabilities=product["capabilities"].as<JsonArrayConst>();
    JsonArrayConst components=product["components"].as<JsonArrayConst>();
    if (capabilities.isNull() || components.isNull())
        return false;

    // Index every declared public channel, including channels that do not
    // currently have a hardware/component mapping.
    for (JsonVariantConst capability : capabilities)
    {
        const char *capabilityId = capability["id"] | "";
        const char *kind = capability["kind"] | "";
        JsonArrayConst channels = capability["channels"].as<JsonArrayConst>();

        if (!capabilityId[0] || !kind[0] || channels.isNull())
            return false;

        for (JsonVariantConst channel : channels)
        {
            const char *channelId = channel["id"] | "";
            if (!channelId[0] || _count >= MAX_CHANNELS)
                return false;

            for (size_t i = 0; i < _count; ++i)
            {
                if (!strcmp(_entries[i].capabilityId,capabilityId) &&
                    !strcmp(_entries[i].channelId,channelId))
                    return false;
            }

            Entry &entry = _entries[_count++];
            entry = Entry{};
            entry.capabilityId = capabilityId;
            entry.channelId = channelId;
            entry.kind = kind;
            entry.declaredValueType = channel["valueType"] | "";
            if (channel["min"].is<double>())
            {
                entry.hasMinimum = true;
                entry.minimum = channel["min"].as<double>();
            }
            if (channel["max"].is<double>())
            {
                entry.hasMaximum = true;
                entry.maximum = channel["max"].as<double>();
            }
        }
    }

    for (JsonObjectConst capability : capabilities) for (JsonObjectConst channel : capability["channels"].as<JsonArrayConst>()) {
        const char *componentId = channel["binding"]["component_id"] | "";
        IComponent *instance = registry.find(componentId);
        bool declared = false;
        for (JsonObjectConst component : components) if (String(component["id"] | "") == componentId) declared = true;
        if (!instance || !declared) return false;
        for (size_t i=0; i<_count; ++i) if (!strcmp(_entries[i].capabilityId,capability["id"]|"") && !strcmp(_entries[i].channelId,channel["id"]|"")) {
            auto &entry = _entries[i]; entry.componentId = componentId; entry.component = instance;
            entry.endpoint = !strcmp(entry.kind,"sensor") ? "get" : "get_set"; entry.mapped = true; ++_mappedCount;
        }
    }

    _ready = true;
    return true;
}

CapabilityChannelResolution CapabilityResolver::resolve(
    const char *capabilityId,
    const char *channelId) const
{
    CapabilityChannelResolution result;
    if (!_ready || !capabilityId || !capabilityId[0] ||
        !channelId || !channelId[0])
        return result;

    for (size_t i = 0; i < _count; ++i)
    {
        const Entry &entry = _entries[i];
        if (strcmp(entry.capabilityId, capabilityId) ||
            strcmp(entry.channelId, channelId))
            continue;

        result.capabilityId = entry.capabilityId;
        result.channelId = entry.channelId;
        result.kind = entry.kind;
        result.declaredValueType = entry.declaredValueType;
        result.hasMinimum = entry.hasMinimum;
        result.hasMaximum = entry.hasMaximum;
        result.minimum = entry.minimum;
        result.maximum = entry.maximum;

        if (!entry.mapped)
        {
            result.status = CapabilityResolutionStatus::SupportedOnly;
            return result;
        }

        result.endpoint = entry.endpoint;
        result.componentId = entry.componentId;
        result.component = entry.component;

        result.status = entry.component &&
                                entry.component->status() == ComponentStatus::Ready
                            ? CapabilityResolutionStatus::Operational
                            : CapabilityResolutionStatus::ComponentNotReady;
        return result;
    }

    return result;
}

bool CapabilityResolver::ready() const
{
    return _ready;
}

size_t CapabilityResolver::channelCount() const
{
    return _count;
}

size_t CapabilityResolver::mappedChannelCount() const
{
    return _mappedCount;
}

} // namespace prakiva
