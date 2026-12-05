#include "components/drivers/prakiva_dormant_virtual_sensor_driver.h"
#include "product/prakiva_resource_manager.h"
#include <cmath>
namespace prakiva {
bool DormantVirtualSensorDriver::get(SensorValue &reading) {
    reading=SensorValue{};
    if (_id.isEmpty()) return true;
    double value=0; uint32_t timestamp=0;
    if (!resourceManager.readNumeric(_id.c_str(), _field.c_str(), value, timestamp)) {
        reading.status=MeasurementStatus::SensorDisconnected;
        return true;
    }
    reading.value.numericValue=String(value, 3);
    reading.value.valueType=ValueType::Float64;
    reading.unit=_unit; reading.timestamp=timestamp;
    reading.valid=true; reading.status=MeasurementStatus::Ok;
    return true;
}
}
