#pragma once
#include "components/core/prakiva_component_registry.h"
namespace prakiva {
// Implemented by the selected product registration; platform startup owns invocation.
bool registerProductDrivers(ComponentRegistry &registry);
}
