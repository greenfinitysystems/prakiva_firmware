#include "components/core/prakiva_component_configuration.h"
#include "components/drivers/prakiva_pwm_actuator_driver.h"
#include <Arduino.h>
#include <cmath>
#include <cstdlib>
namespace prakiva {
bool PwmActuatorDriver::configure(const ComponentConfiguration &setup){
    int pin=-1;if(!setup.gpio("output","output",pin)||!configurePin(pin))return false;
    _minimum=setup.definition["min"]|0.0;_maximum=setup.definition["max"]|100.0;_safe=setup.definition["safe_value"]|0.0;
    _frequency=setup.definition["settings"]["frequency_hz"]|5000U;
    return _minimum<_maximum&&std::isfinite(_safe)&&_safe>=_minimum&&_safe<=_maximum&&_frequency>=1&&_frequency<=40000;
}
bool PwmActuatorDriver::setSafeState(){NumericValue value;char text[48];snprintf(text,sizeof(text),"%.17g",_safe);value.numericValue=text;value.valueType=ValueType::Float64;return set(value);}

bool PwmActuatorDriver::configurePin(int gpio) {
    if (_status != ComponentStatus::NotInitialized || gpio < 0 || gpio > 48) return false;
    _gpio = gpio; return true;
}
bool PwmActuatorDriver::begin() {
    if (_gpio < 0) { _status = ComponentStatus::Error; return false; }
    pinMode(_gpio, OUTPUT);
    analogWriteResolution(_gpio, 8);
    analogWriteFrequency(_gpio, _frequency);
    analogWrite(_gpio, static_cast<uint32_t>((_safe-_minimum)*255.0/(_maximum-_minimum)+0.5));
    _percent = _safe; _status = ComponentStatus::Ready; return true;
}
bool PwmActuatorDriver::get(NumericValue &value) {
    if (_status != ComponentStatus::Ready) return false;
    value.numericValue = String(_percent, 3); value.valueType = ValueType::Float32; return true;
}
bool PwmActuatorDriver::set(const NumericValue &value) {
    if (_status != ComponentStatus::Ready || !value.isValid()) return false;
    char *end = nullptr;
    const double percent = strtod(value.numericValue.c_str(), &end);
    if (end == value.numericValue.c_str() || *end != '\0' || !std::isfinite(percent) || percent < _minimum || percent > _maximum || (_retiring&&percent!=_safe)) return false;
    const uint32_t duty = static_cast<uint32_t>((percent-_minimum) * 255.0 / (_maximum-_minimum) + 0.5);
    analogWrite(_gpio, duty);
    _percent = static_cast<float>(percent); return true;
}
}
