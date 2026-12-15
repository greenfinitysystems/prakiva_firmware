#pragma once

#include "prakiva_component.h"
#include "prakiva_component_types.h"

namespace prakiva
{

    class IActuatorDriver : public IComponent
    {
    public:
        IActuatorDriver *asActuatorDriver() override { return this; }
        // The accepted value type and range are defined by the product/capability
        // declaration and validated by the concrete driver.
        virtual bool get(NumericValue &value) = 0;
        virtual bool set(const NumericValue &value) = 0;
        // Called once per controller loop. Physical actuators need no periodic work;
        // asynchronous transport drivers may override this for nonblocking service.
        // All procedure execution is advanced by the shared procedure runtime.
        virtual void update() {}
        // Asynchronous drivers may lose a previously queued command after acceptance.
        // Ask the scheduler to reassert its current intent once safe recovery completes.
        virtual void retire(bool) {}
        virtual bool needsCommandRefresh() { return false; }
        // Convenience semantic operation used by binary and trigger actuators:
        // true=start/on, false=off/stop-request according to the public type.
        bool setState(bool state)
        {
            NumericValue value;
            value.numericValue = state ? "1" : "0";
            value.valueType = ValueType::UInt32;
            return set(value);
        }
        virtual bool setSafeState() { return setState(false); }
        virtual ~IActuatorDriver() = default;
    };

} // namespace prakiva
