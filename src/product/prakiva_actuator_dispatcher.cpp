#include "product/prakiva_actuator_dispatcher.h"
#include "components/core/prakiva_actuator_driver.h"
#include "scheduler/prakiva_actuator_target.h"
#include <cstdlib>
#include "scripting/prakiva_procedure_ownership.h"

namespace prakiva {
bool dispatchActuatorCommand(const CapabilityChannelResolution &channel,
                             const NumericValue &command, uint32_t owner)
{
    if(!procedureCommandAllowed(channel.capabilityId.c_str(),channel.channelId.c_str(),owner))return false;
    if (!channel.isOperational() || channel.kind != "actuator" || !channel.component)
        return false;
    IActuatorDriver *driver = channel.component->asActuatorDriver();
    if(!driver)return false;
    if(channel.declaredValueType=="trigger")return driver->set(command);
    if(command.valueType!=ValueType::Float32&&command.valueType!=ValueType::Float64)return false;
    char *end=nullptr;const double value=strtod(command.numericValue.c_str(),&end);double physical=0;
    if(end==command.numericValue.c_str()||*end||!actuatorTarget(value,channel.hasMinimum?channel.minimum:0,channel.hasMaximum?channel.maximum:1,channel.declaredValueType=="binary",physical))return false;
    char text[64];snprintf(text,sizeof(text),"%.17g",physical);NumericValue output;output.numericValue=text;output.valueType=channel.declaredValueType=="binary"?ValueType::UInt32:ValueType::Float64;
    const bool accepted=driver->set(output);
    if(accepted)procedureCommandAccepted(channel.capabilityId.c_str(),channel.channelId.c_str(),owner);
    return accepted;
}
}
