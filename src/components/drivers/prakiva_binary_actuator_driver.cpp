#include "components/core/prakiva_component_configuration.h"
#include "components/drivers/prakiva_binary_actuator_driver.h"
#include <Arduino.h>
#include <driver/gpio.h>
namespace prakiva {
bool BinaryActuatorDriver::configure(const ComponentConfiguration &setup){
    int pin=-1;if(!setup.gpio("output","output",pin))return false;
    if(!configurePin(pin))return false;
    _activeLow=setup.definition["settings"]["active_low"]|false;_safe=(setup.definition["safe_value"]|0.0)>0;
    return true;
}
bool BinaryActuatorDriver::configurePin(int gpio) {
    if (_status != ComponentStatus::NotInitialized || gpio < 0 || gpio > 48) return false;
    _gpio = gpio; return true;
}
bool BinaryActuatorDriver::begin() {
    if (_gpio < 0) { _status = ComponentStatus::Error; return false; }
    // Preload the hardware latch before enabling the output. Arduino 3 rejects
    // digitalWrite() until pinMode() has claimed the GPIO bus.
    if (gpio_set_level(static_cast<gpio_num_t>(_gpio), _safe!=_activeLow?HIGH:LOW) != ESP_OK) {
        _status = ComponentStatus::Error; return false;
    }
    pinMode(_gpio, OUTPUT);
    digitalWrite(_gpio, _safe!=_activeLow?HIGH:LOW);
    _on = _safe; _status = ComponentStatus::Ready; return true;
}
bool BinaryActuatorDriver::get(NumericValue &value) {
    if (_status != ComponentStatus::Ready) return false;
    value.numericValue = _on ? "1" : "0"; value.valueType = ValueType::UInt32; return true;
}
bool BinaryActuatorDriver::set(const NumericValue &value) {
    if (_status != ComponentStatus::Ready || (value.valueType != ValueType::UInt32 && value.valueType != ValueType::Int32)) return false;
    if (value.numericValue != "0" && value.numericValue != "1") return false;
    const bool next=value.numericValue=="1";if(_retiring&&next!=_safe)return false;
    _on = next;
    digitalWrite(_gpio, _on!=_activeLow ? HIGH : LOW); return true;
}
}
