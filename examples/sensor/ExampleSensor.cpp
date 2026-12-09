#include "ExampleSensor.h"
#include "components/core/prakiva_component_configuration.h"
#include "core/prakiva_time.h"
namespace prakiva {
bool ExampleSensor::configure(const ComponentConfiguration &setup) {
    _unit=String(setup.definition["unit"]|"n/a");
    // "data" is a port name, NOT a GPIO number; product.json resolves the pin.
    return setup.gpio("data","input",_pin);
}
bool ExampleSensor::begin() {
    if(_pin<0){_status=ComponentStatus::Error;return false;}
    // TODO initialize your sensor library here. Report initialization failure.
    _status=ComponentStatus::Ready;return true;
}
void ExampleSensor::update() {
    // TODO progress asynchronous conversions if needed. No long delay()/wait loop.
    // Do not publish a sensor sample here; get() publishes once per controller cycle.
}
bool ExampleSensor::get(SensorValue &reading) {
    reading=SensorValue();reading.unit=_unit;
    uint32_t now=0;if(getCurrentUnixTime(now))reading.timestamp=now;
    // TODO obtain a bounded reading or the conversion completed by update().
    // On success: set value.numericValue, value.valueType, valid=true, status=Ok.
    // This untouched template intentionally reports INVALID, never a fake good zero.
    reading.valid=false;reading.status=MeasurementStatus::Invalid;
    return _status==ComponentStatus::Ready;
}
}
