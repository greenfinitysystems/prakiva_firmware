#include "components/drivers/prakiva_remote_http_actuator_driver.h"
#include "product/prakiva_resource_manager.h"
#include <cmath>
#include <cstdlib>
namespace prakiva {
void RemoteHttpActuatorDriver::refresh() {
    if (!_pending) return;
    bool success=false;
    if (resourceManager.commandCompleted(_id.c_str(), _sequence, success)) {
        if (success) _accepted=_submitted;
        _pending=false;
    }
}
bool RemoteHttpActuatorDriver::get(NumericValue &value) {
    refresh(); value=_accepted; return value.isValid();
}
bool RemoteHttpActuatorDriver::set(const NumericValue &value) {
    refresh();
    if (_status!=ComponentStatus::Ready || _id.isEmpty() || _pending || !value.isValid()) return false;
    char *end=nullptr; const char *text=value.numericValue.c_str();
    double number=strtod(text,&end);
    if (end==text || *end || !std::isfinite(number)) return false;
    JsonDocument command{prakiva::psramJsonAllocator()};
    if (!command.set(number)) return false;
    if (resourceManager.submitCommand(_id.c_str(),command.as<JsonVariantConst>(),_sequence)) return false;
    _submitted=value; _pending=true; return true;
}
}
