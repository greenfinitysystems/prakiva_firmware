#pragma once
#include "components/core/prakiva_component_registry.h"
namespace prakiva {
// Implemented by product/registration.cpp; platform startup owns invocation.
bool registerProductDrivers(ComponentRegistry &registry);
}
