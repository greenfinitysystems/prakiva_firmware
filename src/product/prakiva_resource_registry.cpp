#include "core/prakiva_psram_allocator.h"
#include "product/prakiva_resource_registry.h"
#include <cstring>
#include <utility>

namespace prakiva
{
bool ResourceRegistry::initialize(JsonArrayConst declarations)
{
    _declarations.clear();
    _productCount = 0;
    if (declarations.isNull() || declarations.size() > MAX_RESOURCE_INSTANCES)
        return false;
    JsonArray entries = _declarations.to<JsonArray>();
    for (JsonVariantConst declaration : declarations)
    {
        const char *id = declaration["id"] | "";
        const char *type = declaration["type"] | "";
        if (!declaration.is<JsonObjectConst>() || !id[0] || !type[0] ||
            !find(id).isNull() || !entries.add(declaration))
        {
            _declarations.clear();
            return false;
        }
    }
    if (_declarations.overflowed())
    {
        _declarations.clear();
        return false;
    }
    _productCount = entries.size();
    return true;
}

bool ResourceRegistry::isProductResource(const char *id) const
{
    if (!id || !id[0]) return false;
    for (size_t i = 0; i < _productCount; ++i)
        if (strcmp(at(i)["id"] | "", id) == 0) return true;
    return false;
}

bool ResourceRegistry::registerUserResources(JsonObjectConst declarations)
{
    // Boot-only registration; no replacement of live declarations.
    if (userCount() != 0 || declarations.size() > MAX_RESOURCE_INSTANCES - _productCount)
        return false;
    if (declarations.size() == 0) return true;
    JsonDocument staged{prakiva::psramJsonAllocator()};
    if (!staged.set(_declarations.as<JsonArrayConst>())) return false;
    JsonArray entries = staged.as<JsonArray>();
    for (JsonPairConst pair : declarations)
    {
        const char *id = pair.key().c_str();
        if (!id[0] || !find(id).isNull() || !pair.value().is<JsonObjectConst>())
            return false;
        JsonObject entry = entries.add<JsonObject>();
        if (entry.isNull() || !entry.set(pair.value().as<JsonObjectConst>())) return false;
        entry["id"] = String(id);
        entry["type"] = "endpoint";
        entry["origin"] = "user";
        if (staged.overflowed()) return false;
    }
    // Swap only after the complete set has been constructed successfully.
    _declarations = std::move(staged);
    return true;
}

JsonObjectConst ResourceRegistry::find(const char *id) const
{
    if (id && id[0])
        for (JsonObjectConst entry : _declarations.as<JsonArrayConst>())
            if (strcmp(entry["id"] | "", id) == 0)
                return entry;
    return JsonObjectConst();
}

JsonObjectConst ResourceRegistry::at(size_t index) const
{
    return _declarations.as<JsonArrayConst>()[index].as<JsonObjectConst>();
}

size_t ResourceRegistry::instanceCount() const
{
    return _declarations.as<JsonArrayConst>().size();
}
} // namespace prakiva
