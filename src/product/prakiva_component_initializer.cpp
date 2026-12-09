#include "core/prakiva_log.h"
#include "product/prakiva_endpoint_contract.h"
#include "core/prakiva_psram_allocator.h"
#include "components/drivers/prakiva_procedure_actuator_driver.h"
#include <ArduinoJson.h>
#include <cmath>

#include "product/prakiva_component_initializer.h"
#include "core/prakiva_json.h"
#include "components/drivers/prakiva_pwm_actuator_driver.h"
#include "components/drivers/prakiva_binary_actuator_driver.h"
#include "components/drivers/prakiva_dht11_sensor_driver.h"
#include "components/drivers/prakiva_ds18b20_sensor_driver.h"
#include "components/drivers/prakiva_dummy_sensor_driver.h"
#include "components/drivers/prakiva_remote_http_actuator_driver.h"

namespace prakiva
{
namespace
{
struct ComponentNode
{
    String id;
    String type;
    IComponent *component = nullptr;
};

ProductComponentInitializationResult failure(
    ProductComponentInitializationError error,
    const String &componentId = String(),
    size_t initialized = 0)
{
    ProductComponentInitializationResult result;
    result.error = error;
    result.componentId = componentId;
    result.initializedCount = initialized;
    return result;
}

int findNode(const ComponentNode *nodes, size_t count, const char *id)
{
    if (!id || !id[0])
        return -1;
    for (size_t i = 0; i < count; ++i)
        if (nodes[i].id == id)
            return static_cast<int>(i);
    return -1;
}

// Bindings are validated against the candidate declarations, not the previous boot's registry.
bool validateBinding(JsonObjectConst configuration, JsonObjectConst entry, bool input) {
    if(input && entry["function_id"].is<const char *>()) {
        if(entry.size()!=2 || !entry["return_field"].is<const char *>()) return false;
        String type=configuration["functions"][entry["function_id"].as<const char *>()]["returns"][entry["return_field"].as<const char *>()] | "";
        return type=="float" || type=="int" || type=="bool";
    }
    if (entry.size() != (input ? 2u : 1u) || !entry["resource_id"].is<const char *>()) return false;
    const char *id=entry["resource_id"].as<const char *>();
    JsonObjectConst resource=configuration["user_resources"][id].as<JsonObjectConst>();
    if (!*id || resource.isNull()) return false;
    if (!input) return endpointCanBindActuator(resource);
    if (!entry["return_field"].is<const char *>()) return false;
    String type=resource["returns"][entry["return_field"].as<const char *>()] | "";
    return type=="float" || type=="int" || type=="bool";
}
bool configureRemoteActuators(JsonObjectConst manifest, ComponentRegistry &registry,
    JsonObjectConst configuration, bool apply, String &errorMessage) {
    JsonVariantConst raw=configuration["remote_actuators"];
    if (!raw.isUnbound() && !raw.is<JsonObjectConst>()) { errorMessage="Invalid remote_actuators"; return false; }
    JsonObjectConst entries=raw.as<JsonObjectConst>();
    for (JsonPairConst pair:entries) {
        bool found=false;JsonObjectConst definition;
        for (JsonVariantConst c:manifest["components"].as<JsonArrayConst>())
            if (String(c["id"] | "")==pair.key().c_str() && String(c["driver"] | "")=="RemoteHttpActuatorDriver") {found=true;definition=c.as<JsonObjectConst>();}
        if (!found || !validateBinding(configuration,pair.value().as<JsonObjectConst>(),false)) {
            errorMessage=String("Invalid OUT binding: ")+pair.key().c_str(); return false;
        }
        JsonVariantConst endpoint=configuration["user_resources"][pair.value()["resource_id"]|""];
        const String argumentType=endpoint["arguments"][endpoint["command_field"]|""]|"";
        const double safe=definition["safe_value"]|0.0;
        if((argumentType=="bool"&&String(definition["value_type"]|"")!="binary")||(argumentType=="int"&&std::floor(safe)!=safe)) {
            errorMessage="Endpoint argument cannot represent the actuator type or safe value";return false;
        }
        // One component owns each numeric OUT resource; completion is sequence-specific.
        for (JsonPairConst other:entries) if (String(other.key().c_str())!=pair.key().c_str() &&
            String(other.value()["resource_id"] | "")==String(pair.value()["resource_id"] | "")) {
            errorMessage="OUT resource bound more than once"; return false;
        }
    }
    if (apply) for (JsonVariantConst c:manifest["components"].as<JsonArrayConst>()) {
        if (String(c["driver"] | "")!="RemoteHttpActuatorDriver") continue;
        const char *id=c["id"] | "";
        auto *component=registry.find(id);
        if (!component || !component->asActuatorDriver()) return false;
        auto *driver=static_cast<RemoteHttpActuatorDriver *>(component->asActuatorDriver());
        driver->configure(c["min"]|0.,c["max"]|100.,String(c["value_type"]|"")=="binary",c["safe_value"]|0.);
        driver->bindResource(String(entries[id]["resource_id"] | ""));
    }
    return true;
}

} // namespace
bool validateRemoteActuatorConfiguration(JsonObjectConst manifest,ComponentRegistry &registry,JsonObjectConst configuration,String &error) {
    return configureRemoteActuators(manifest,registry,configuration,false,error);
}

ProductComponentInitializationResult initializeProductComponents(
    JsonObjectConst manifest,
    ComponentRegistry &registry,
    const ResourceRegistry &resources,
    const String &configurationJson)
{
    if (manifest.isNull())
        return failure(ProductComponentInitializationError::InvalidRuntimeManifest);

    JsonArrayConst components = manifest["components"].as<JsonArrayConst>();
    if (components.isNull() || components.size() == 0 ||
        components.size() > MAX_COMPONENT_INSTANCES)
        return failure(ProductComponentInitializationError::InvalidRuntimeManifest);

    const size_t count = components.size();
    if (registry.instanceCount() != count)
        return failure(ProductComponentInitializationError::ComponentCountMismatch);

    ComponentNode nodes[MAX_COMPONENT_INSTANCES];
    size_t index = 0;
    for (JsonVariantConst declaration : components)
    {
        const char *id = declaration["id"] | "";
        const char *type = declaration["component_type"] | "";
        if (!id[0] || findNode(nodes, index, id) >= 0)
            return failure(ProductComponentInitializationError::InvalidComponentDeclaration, id);

        IComponent *component = registry.find(id);
        if (!component)
            return failure(ProductComponentInitializationError::ComponentNotFound, id);

        nodes[index].id = id;
        nodes[index].type = type;
        nodes[index].component = component;

        if (nodes[index].type == "sensor" && !component->asSensorDriver())
            return failure(ProductComponentInitializationError::SensorInterfaceMismatch, id);
        if ((nodes[index].type == "physical_actuator" || nodes[index].type == "remote_actuator" || nodes[index].type == "actuator") && !component->asActuatorDriver())
            return failure(ProductComponentInitializationError::ActuatorInterfaceMismatch, id);

        if (!declaration["inputs"].isUnbound() || !declaration["actuators"].isUnbound())
            return failure(ProductComponentInitializationError::InvalidComponentDeclaration, id);

        ++index;
    }

    for(JsonObjectConst declaration:components)if(declaration["driver"]=="ProcedureActuatorDriver") {
        auto *driver=static_cast<ProcedureActuatorDriver*>(registry.find(declaration["id"]|""));
        if(!driver||!declaration["procedure_id"].is<const char*>())return failure(ProductComponentInitializationError::InvalidComponentDeclaration);
        driver->configure(declaration["procedure_id"].as<String>());
    }
    // Resolve physical output resources exclusively from the product manifest.
    // DummyActuatorDriver deliberately does not claim its reserved GPIO.
    bool claimedPins[49] = {};
    for (JsonVariantConst declaration : components)
    {
        const String driverType = declaration["driver"] | "";
        const bool pwm = driverType == "PwmActuatorDriver";
        const bool binary = driverType == "BinaryActuatorDriver";
        if (!pwm && !binary)
            continue;
        const char *id = declaration["id"] | "";
        JsonObjectConst refs = declaration["resources"].as<JsonObjectConst>();
        const char *resourceId = refs["output"] | "";
        if (!resourceId[0] || String(declaration["component_type"] | "") != "physical_actuator")
            return failure(ProductComponentInitializationError::InvalidComponentDeclaration, id);
        const JsonObjectConst resource = resources.find(resourceId);
        if (resource.isNull() || String(resource["type"] | "") != "gpio" ||
            String(resource["direction"] | "") != "output" || !resource["gpio"].is<int>())
            return failure(ProductComponentInitializationError::InvalidComponentDeclaration, id);
        const int pin = resource["gpio"].as<int>();
        // ESP32-S3 pin range alone does not imply electrical suitability.
        // Only GPIOs declared as safe physical outputs in this product are permitted.
        // These are generic S3 output exclusions, not an aquarium GPIO map.
        if (pin < 0 || pin > 48 || claimedPins[pin] ||
            pin == 0 || pin == 3 || pin == 19 || pin == 20 ||
            (pin >= 26 && pin <= 37) || pin == 45 || pin == 46)
            return failure(ProductComponentInitializationError::InvalidComponentDeclaration, id);
        IComponent *instance = registry.find(id);
        bool configured = false;
        if (pwm)
        {
            auto *driver = static_cast<PwmActuatorDriver *>(instance);
            configured = driver && driver->configurePin(pin);
        }
        else
        {
            auto *driver = static_cast<BinaryActuatorDriver *>(instance);
            configured = driver && driver->configurePin(pin);
        }
        if (!configured)
            return failure(ProductComponentInitializationError::InvalidComponentDeclaration, id);
        claimedPins[pin] = true;
        PRAKIVA_LOGD("PRODUCT", "Bound %s to GPIO%d (resource=%s)", id, pin, resourceId);
    }

    // Bind DHT11 physical sensor inputs using the product specification, not
    // a driver-side hardcoded pin. Both logical channels share the same wire.
    int dhtPin = -1;
    for (JsonVariantConst declaration : components)
    {
        const String type = declaration["driver"] | "";
        if (type != "Dht11TemperatureDriver" && type != "Dht11HumidityDriver") continue;
        const char *id = declaration["id"] | "";
        if (String(declaration["component_type"] | "") != "sensor")
            return failure(ProductComponentInitializationError::InvalidComponentDeclaration, id);
        const char *resourceId = declaration["resources"]["data"] | "";
        const JsonObjectConst resource = resources.find(resourceId);
        if (resource.isNull() || String(resource["type"] | "") != "gpio" ||
            String(resource["direction"] | "") != "input" || !resource["gpio"].is<int>())
            return failure(ProductComponentInitializationError::InvalidComponentDeclaration, id);
        const int pin = resource["gpio"].as<int>();
        if (pin < 0 || pin > 48 || (dhtPin >= 0 && dhtPin != pin) || claimedPins[pin] ||
            pin == 0 || pin == 3 || pin == 19 || pin == 20 ||
            (pin >= 26 && pin <= 37) || pin == 45 || pin == 46)
            return failure(ProductComponentInitializationError::InvalidComponentDeclaration, id);
        auto *driver = static_cast<Dht11SensorDriver *>(registry.find(id));
        if (!driver || !driver->configurePin(pin))
            return failure(ProductComponentInitializationError::InvalidComponentDeclaration, id);
        dhtPin = pin;
        PRAKIVA_LOGD("PRODUCT", "Bound %s to DHT11 GPIO%d", id, pin);
    }

    // DS18B20 physical water-temperature probe; GPIO from product specification.
    for (JsonVariantConst declaration : components)
    {
        if (String(declaration["driver"] | "") != "Ds18b20SensorDriver") continue;
        const char *id = declaration["id"] | "";
        if (String(declaration["component_type"] | "") != "sensor")
            return failure(ProductComponentInitializationError::InvalidComponentDeclaration, id);
        const char *resourceId = declaration["resources"]["data"] | "";
        const JsonObjectConst resource = resources.find(resourceId);
        if (resource.isNull() || String(resource["type"] | "") != "gpio" ||
            String(resource["direction"] | "") != "input" || !resource["gpio"].is<int>())
            return failure(ProductComponentInitializationError::InvalidComponentDeclaration, id);
        const int pin = resource["gpio"].as<int>();
        if (pin < 0 || pin > 48 || pin == dhtPin || claimedPins[pin] ||
            pin == 0 || pin == 3 || pin == 19 || pin == 20 ||
            (pin >= 26 && pin <= 37) || pin == 45 || pin == 46)
            return failure(ProductComponentInitializationError::InvalidComponentDeclaration, id);
        auto *driver = static_cast<Ds18b20SensorDriver *>(registry.find(id));
        if (!driver || !driver->configurePin(pin))
            return failure(ProductComponentInitializationError::InvalidComponentDeclaration, id);
        PRAKIVA_LOGD("PRODUCT", "Bound %s to DS18B20 GPIO%d", id, pin);
    }

    // Simulators are developer-owned local resources, not parameterised virtual sensors.
    for(JsonVariantConst declaration:components) {
        if(String(declaration["driver"] | "")!="DummySensorDriver")continue;
        auto *driver=static_cast<DummySensorDriver *>(registry.find(declaration["id"] | ""));
        JsonObjectConst simulation=declaration["simulation"];
        driver->setMeasurementUnit(String(declaration["unit"] | "n/a"));
        driver->configureSimulation(simulation["value"] | 0.0,simulation["min"] | 0.0,simulation["max"] | 1.0,(simulation["random"] | 0)==1);
    }

    // Apply saved OUT destination bindings after dependencies are bound and
    // before driver initialization. Transport topology remains boot-owned.
    JsonDocument configurationDocument{prakiva::psramJsonAllocator()};
    if (configurationJson.length() > 0)
    {
        const DeserializationError configurationParseError = deserializeJson(
            configurationDocument,
            configurationJson,
            DeserializationOption::NestingLimit(JSON_NESTING_LIMIT));
        if (configurationParseError)
        {
            PRAKIVA_LOGE("PRODUCT", "saved configuration parse failed: %s (bytes=%u, nesting_limit=%u)",
                configurationParseError.c_str(),
                static_cast<unsigned>(configurationJson.length()),
                JSON_NESTING_LIMIT);
            return failure(ProductComponentInitializationError::InvalidRuntimeManifest);
        }
    }

    String parameterError;
    if (!configureRemoteActuators(manifest, registry,
            configurationDocument.as<JsonObjectConst>(), true, parameterError))
        return failure(ProductComponentInitializationError::InvalidComponentDeclaration, parameterError);
    // Procedure dependencies and channel ownership belong to the procedure
    // runtime. Physical/resource drivers initialize in product declaration order.
    ProductComponentInitializationResult result;
    for (size_t position = 0; position < count; ++position)
    {
        const ComponentNode &node = nodes[position];
        if (!registry.beginComponent(node.id.c_str()))
        {
            result.success = false;
            result.error = ProductComponentInitializationError::ComponentBeginFailed;
            result.componentId = node.id;
            continue;
        }
        ++result.initializedCount;
    }

    if (result.error == ProductComponentInitializationError::None)
        result.success = true;
    return result;
}

} // namespace prakiva
