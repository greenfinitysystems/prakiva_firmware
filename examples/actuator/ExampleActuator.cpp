#include "ExampleActuator.h"
#include "components/core/prakiva_component_configuration.h"
namespace prakiva {
bool ExampleActuator::configure(const ComponentConfiguration &setup) {
    // TODO read and validate settings/resources. Return false if anything is missing.
    (void)setup;return true;
}
bool ExampleActuator::begin() {
    // TODO initialize hardware to its declared safe state BEFORE reporting Ready.
    // This untouched template refuses to initialize or accept commands.
    _status=ComponentStatus::Error;return false;
}
bool ExampleActuator::set(const NumericValue &value) {
    // TODO validate destination-unit command, apply it, then report acceptance.
    // Dispatcher already normalizes/scales once; do not scale a second time.
    // Sequences belong to native/Lua procedures, not a private driver scheduler.
    (void)value;return false;
}
}
