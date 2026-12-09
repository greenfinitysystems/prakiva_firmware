#pragma once

#include <Arduino.h>
#include <stdint.h>

namespace prakiva
{

    class ISensorDriver;
    class IActuatorDriver;
    struct ComponentConfiguration;

    enum class ComponentStatus : uint8_t
    {
        NotInitialized = 0,
        Ready,
        Error
    };

    class IComponent
    {
    public:
        // Read product settings before begin(). Copy required values; do not keep
        // configuration views or touch hardware here. Failure aborts initialization.
        virtual bool configure(const ComponentConfiguration &) { return true; }
        virtual bool begin() = 0;
        virtual ComponentStatus status() const = 0;
        virtual ISensorDriver *asSensorDriver() { return nullptr; }
        virtual IActuatorDriver *asActuatorDriver() { return nullptr; }
        virtual ~IComponent() = default;
    };

} // namespace prakiva
