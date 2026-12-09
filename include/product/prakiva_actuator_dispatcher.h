#pragma once

#include "components/core/prakiva_component_types.h"
#include "product/prakiva_capability_resolver.h"

namespace prakiva {
// Common execution boundary for already-resolved actuator channels.
// Non-trigger input is a finite normalized float, clipped to 0..1 then mapped
// once to destination units. Binary positive is ON. Trigger input is unchanged.
// The concrete driver owns transport, GPIO access and operation semantics.
// Returns false when the channel is unavailable or the driver rejects the command.
bool dispatchActuatorCommand(const CapabilityChannelResolution &channel,
                             const NumericValue &command, uint32_t owner = 0);
}
