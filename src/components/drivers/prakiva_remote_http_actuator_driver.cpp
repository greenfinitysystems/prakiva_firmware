#include "components/drivers/prakiva_remote_http_actuator_driver.h"
#include "product/prakiva_resource_manager.h"
#include <cmath>
#include <cstdlib>
namespace prakiva {
void RemoteHttpActuatorDriver::refresh() {
    // A successful acknowledgement may subsequently be revoked by transport loss.
    if (!_pending && !_accepted.isValid()) return;
    bool success=false;
    if (resourceManager.commandCompleted(_id.c_str(), _sequence, success)) {
        if (success && !_pending)return;
        if (success) {_accepted=_submitted;_needsSafe=_safeRequested||(_retiring && _submitted.numericValue.toDouble()!=_safe);}
        else {_accepted=NumericValue{};_needsSafe=true;_recoverCommand=true;}
        _pending=false;
    }
}
void RemoteHttpActuatorDriver::update() {
    refresh();
    if(!_needsSafe || _pending || _id.isEmpty() || (_lastSafeAttempt && millis()-_lastSafeAttempt<5000))return;
    _lastSafeAttempt=millis();
    setSafeState();
}
bool RemoteHttpActuatorDriver::setSafeState() {
    _safeRequested=true;_needsSafe=true;
    char text[48];snprintf(text,sizeof(text),"%.17g",_safe);
    NumericValue safe;safe.numericValue=text;safe.valueType=ValueType::Float64;return submit(safe,true);
}
bool RemoteHttpActuatorDriver::get(NumericValue &value) {
    refresh(); value=_accepted; return value.isValid();
}
bool RemoteHttpActuatorDriver::set(const NumericValue &value) {
    return submit(value,false);
}
bool RemoteHttpActuatorDriver::submit(const NumericValue &value,bool safeCommand) {
    refresh();
    if(!safeCommand&&_needsSafe)return false;
    if (_status!=ComponentStatus::Ready || _id.isEmpty() || _pending || !value.isValid()) return false;
    char *end=nullptr; const char *text=value.numericValue.c_str();
    double number=strtod(text,&end);
    if (end==text || *end || !std::isfinite(number) || number<_minimum || number>_maximum || (_retiring && number!=_safe) || (_binary && number!=0 && number!=1)) return false;
    JsonDocument command{prakiva::psramJsonAllocator()};
    if (!command.set(number)) return false;
    if (resourceManager.submitCommand(_id.c_str(),command.as<JsonVariantConst>(),_sequence)) return false;
    _submitted=value;if(_binary){_submitted.numericValue=number==0?"0":"1";_submitted.valueType=ValueType::UInt32;} _pending=true;
    if(!safeCommand)_recoverCommand=false;
    else _safeRequested=false;
    return true;
}
}
