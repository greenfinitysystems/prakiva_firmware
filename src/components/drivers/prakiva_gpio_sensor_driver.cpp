#include "components/drivers/prakiva_gpio_sensor_driver.h"
#include "components/core/prakiva_component_configuration.h"
#include "core/prakiva_time.h"
#include <cmath>
namespace prakiva {
bool GpioSensorDriver::configure(const ComponentConfiguration &setup){
    if(!setup.gpio("data","input",_gpio))return false;
    JsonObjectConst settings=setup.definition["settings"];
    _activeLow=settings["active_low"]|false;const char *pull=settings["pull"]|"none";
    _pull=!strcmp(pull,"up")?INPUT_PULLUP:!strcmp(pull,"down")?INPUT_PULLDOWN:INPUT;
    _scale=settings["scale"]|1.0;_offset=settings["offset"]|0.0;_unit=setup.definition["unit"]|"";
    return std::isfinite(_scale)&&std::isfinite(_offset);
}
bool GpioSensorDriver::begin(){if(_gpio<0)return false;pinMode(_gpio,_adc?INPUT:_pull);_status=ComponentStatus::Ready;return true;}
bool GpioSensorDriver::get(SensorValue &reading){
    if(_status!=ComponentStatus::Ready)return false;
    const double value=_adc?analogRead(_gpio)*_scale+_offset:((digitalRead(_gpio)!=LOW)!=_activeLow?1.0:0.0);
    reading=SensorValue{};char number[48];snprintf(number,sizeof(number),"%.12g",value);
    reading.value.numericValue=number;reading.value.valueType=ValueType::Float64;reading.unit=_unit;
    uint32_t now=0;reading.timestamp=getCurrentUnixTime(now)?now:0;reading.valid=std::isfinite(value);reading.status=reading.valid?MeasurementStatus::Ok:MeasurementStatus::Invalid;
    return true;
}
}
