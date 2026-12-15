#include "core/prakiva_psram_allocator.h"
#include "core/prakiva_log.h"
#include <ArduinoJson.h>
#include <cmath>

#include "product/prakiva_product_spec_processor.h"
#include "product/prakiva_user_resource_config.h"

namespace prakiva
{
namespace
{
ProductSpecResult fail(ProductSpecError error, const String &productId = String(), size_t created = 0)
{
    ProductSpecResult result;
    result.error = error;
    result.productId = productId;
    result.componentsCreated = created;
    return result;
}

bool hasId(JsonArrayConst entries, const char *id)
{
    for (JsonVariantConst entry : entries)
    {
        if (String(entry["id"] | "") == id)
            return true;
    }
    return false;
}

bool hasComponent(JsonArrayConst components, const char *id)
{
    return hasId(components, id);
}

bool hasResource(JsonArrayConst resources, const char *id)
{
    return hasId(resources, id);
}

bool validateUniqueIds(JsonArrayConst entries)
{
    for (size_t i = 0; i < entries.size(); ++i)
    {
        const char *id = entries[i]["id"] | "";
        if (!id[0])
            return false;
        for (size_t j = i + 1; j < entries.size(); ++j)
        {
            if (String(id) == (entries[j]["id"] | ""))
                return false;
        }
    }
    return true;
}

} // namespace

ProductSpecResult processProductSpecification(
    JsonDocument &source,
    ComponentRegistry &registry,
    JsonDocument &product)
{
    if (!source.is<JsonObject>()) return fail(ProductSpecError::InvalidJson);

    JsonObjectConst spec = source["specification"].as<JsonObjectConst>();
    const char *productId = spec["product_id"] | "";
    if (!spec || !productId[0])
        return fail(ProductSpecError::MissingProductId);

    JsonArrayConst resources = source["resources"].as<JsonArrayConst>();
    JsonArrayConst components = source["components"].as<JsonArrayConst>();
    JsonArrayConst capabilities = source["capabilities"].as<JsonArrayConst>();
    if (resources.isNull() || components.isNull() || capabilities.isNull())
        return fail(ProductSpecError::MissingArray, productId);

    if (!validateUserResourceCapabilities(source["user_resource_capabilities"], resources.size()))
        return fail(ProductSpecError::InvalidEntry, productId);

    if (!validateUniqueIds(resources) || !validateUniqueIds(components) ||
        !validateUniqueIds(capabilities))
        return fail(ProductSpecError::DuplicateId, productId);

    if (!source["history_policy"].isUnbound() && !source["history_policy"].isNull())
    {
        JsonObjectConst historyPolicy = source["history_policy"].as<JsonObjectConst>();
        if (historyPolicy.isNull() || !historyPolicy["enabled"].is<bool>() ||
            !historyPolicy["aggregation_window_seconds"].is<uint32_t>() ||
            !historyPolicy["retention_points"].is<uint16_t>() ||
            historyPolicy["aggregation_window_seconds"].as<uint32_t>() < 2 ||
            historyPolicy["aggregation_window_seconds"].as<uint32_t>() > 86400 ||
            historyPolicy["retention_points"].as<uint16_t>() == 0 ||
            historyPolicy["retention_points"].as<uint16_t>() > 288)
            return fail(ProductSpecError::InvalidHistoryPolicy, productId);
    }

    if (((components.size() == 0 || capabilities.size() == 0) && source["hardware_capabilities"]["drivers"].size()==0) ||
        components.size() > MAX_COMPONENT_INSTANCES ||
        registry.instanceCount() + components.size() > MAX_COMPONENT_INSTANCES)
        return fail(ProductSpecError::RegistryCapacityExceeded, productId);

    // Public capability contract validation. Sensor min/max values define the
    // nominal display scale for gauges/bars; they do not clamp measurements.
    for (JsonVariantConst capability : capabilities)
    {
        const char *kind = capability["kind"] | "";
        JsonArrayConst channels = capability["channels"].as<JsonArrayConst>();
        if (!kind[0] || channels.isNull() || channels.size() == 0)
            return fail(ProductSpecError::InvalidEntry, productId);

        for (JsonVariantConst channel : channels)
        {
            const char *valueType = channel["valueType"] | "";
            if (!valueType[0])
                return fail(ProductSpecError::InvalidEntry, productId);
            if (!channel["command"].isUnbound() &&
                (String(kind) != "actuator" || String(channel["command"] | "") !=
                    (String(valueType) == "trigger" ? "trigger" : "state")))
                return fail(ProductSpecError::InvalidEntry, productId);

            const bool needsRange = String(kind) == "sensor" ||
                                    (String(kind) == "actuator" && String(valueType) == "analog");
            if (needsRange)
            {
                if (!channel["min"].is<float>() || !channel["max"].is<float>() ||
                    channel["min"].as<double>() >= channel["max"].as<double>())
                    return fail(ProductSpecError::InvalidEntry, productId);
            }
        }
    }

    // Validate resources and driver declarations before creating anything.
    for (JsonVariantConst resource : resources)
    {
        const char *id = resource["id"] | "";
        const char *type = resource["type"] | "";
        if (!id[0] || !type[0])
            return fail(ProductSpecError::InvalidEntry, productId);
        if (String(type) == "gpio")
        {
            if (!resource["gpio"].is<int>() || resource["gpio"].as<int>() < 0 ||
                resource["gpio"].as<int>() > 48)
                return fail(ProductSpecError::InvalidEntry, productId);
        }
        else if (String(type) == "http")
        {
            if (!resource["url"].is<const char *>() ||
                !String(resource["url"].as<const char *>()).startsWith("http://") ||
                String(resource["method"] | "") != "POST")
                return fail(ProductSpecError::InvalidEntry, productId);
        }
    }

    for (JsonVariantConst component : components)
    {
        const char *id = component["id"] | "";
        const char *driver = component["driver"] | "";
        if (!id[0] || !driver[0])
            return fail(ProductSpecError::InvalidEntry, productId);
        if (registry.hasComponent(id))
            return fail(ProductSpecError::DuplicateId, productId);
        if (!registry.hasFactory(driver))
            return fail(ProductSpecError::UnknownDriver, productId);

        JsonObjectConst componentResources = component["resources"].as<JsonObjectConst>();
        for (JsonPairConst resourceRef : componentResources)
        {
            const char *resourceId = resourceRef.value().as<const char *>();
            if (!resourceId || !hasResource(resources, resourceId))
                return fail(ProductSpecError::UnknownResource, productId);
        }
    }

    // Operations declare dependencies and ownership on procedures, never drivers.
    for (JsonVariantConst component : components)
    {
        const char *componentType = component["component_type"] | "";

        if (componentType[0] &&
            String(componentType) != "sensor" &&
            String(componentType) != "physical_actuator" &&
            String(componentType) != "remote_actuator" &&
            String(componentType) != "actuator" &&
            String(componentType) != "service")
            return fail(ProductSpecError::InvalidComponentDependency, productId);

        if(!component["inputs"].isUnbound()||!component["actuators"].isUnbound())
            return fail(ProductSpecError::InvalidComponentDependency, productId);

        if(!component["parameters"].isNull())
            return fail(ProductSpecError::InvalidEntry,productId);
    }

    // Each public channel owns its binding. Discovery and runtime use the same document.
    for (JsonObjectConst capability : capabilities) for (JsonObjectConst channel : capability["channels"].as<JsonArrayConst>()) {
        const char *componentId = channel["binding"]["component_id"] | "";
        if (!*componentId || !hasComponent(components, componentId))
            return fail(ProductSpecError::InvalidMapping, productId);
    }
    if (source.overflowed())
        return fail(ProductSpecError::ProjectionFailed, productId);

    ProductSpecResult result;
    result.productId = productId;

    for (JsonVariantConst component : components)
    {
        const char *id = component["id"] | "";
        const char *driver = component["driver"] | "";
        if (!registry.create(id, driver)) {
            PRAKIVA_LOGE("PRODUCT", "Cannot create component=%s driver=%s registry_error=%u; check selected product registration.cpp",
                id,driver,static_cast<unsigned>(registry.lastError()));
            return fail(ProductSpecError::ComponentCreationFailed, productId, result.componentsCreated);
        }
        ++result.componentsCreated;
    }

    product = std::move(source);
    result.success = true;
    result.error = ProductSpecError::None;
    return result;
}

} // namespace prakiva
