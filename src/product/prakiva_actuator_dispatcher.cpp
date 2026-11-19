#include "product/prakiva_actuator_dispatcher.h"
#include "components/core/prakiva_actuator_driver.h"

namespace prakiva {
bool dispatchActuatorCommand(const CapabilityChannelResolution &channel,
                             const NumericValue &command)
{
    if (!channel.isOperational() || channel.kind != "actuator" || !channel.component)
        return false;
    IActuatorDriver *driver = channel.component->asActuatorDriver();
    return driver && driver->set(command);
}
}
