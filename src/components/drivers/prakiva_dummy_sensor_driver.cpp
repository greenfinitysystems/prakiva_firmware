#include "components/core/prakiva_component_configuration.h"
#include "components/drivers/prakiva_dummy_sensor_driver.h"
#include "core/prakiva_time.h"
#include <cmath>
#include <esp_system.h>

namespace prakiva
{
    bool DummySensorDriver::begin()
    {
        _status = ComponentStatus::Ready;
        return true;
    }
    bool DummySensorDriver::get(SensorValue &reading)
    {
        if (_status != ComponentStatus::Ready)
            return false;
        float value = _value;
        if (_random && _max > _min)
            value = _min + (_max - _min) * (static_cast<double>(esp_random()) / 4294967295.0);
        reading = SensorValue();
        reading.value.numericValue = String(value, 3);
        reading.value.valueType = ValueType::Float32;
        reading.unit = _unit;
        uint32_t now = 0;
        reading.timestamp = getCurrentUnixTime(now) ? now : 0;
        reading.valid = true;
        reading.status = MeasurementStatus::Ok;
        return true;
    }
}

namespace prakiva {
bool DummySensorDriver::configure(const ComponentConfiguration &setup) {
    if(String(setup.definition["component_type"]|"")!="sensor")return false;
    JsonObjectConst simulation=setup.definition["simulation"];
    setMeasurementUnit(String(setup.definition["unit"]|"n/a"));
    configureSimulation(simulation["value"]|0.0,simulation["min"]|0.0,simulation["max"]|1.0,(simulation["random"]|0)==1);
    return true;
}
}
