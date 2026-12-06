#pragma once
#include "components/core/prakiva_sensor_driver.h"
namespace prakiva {
// Logical sensor slot. Its resource source is resolved from the process image.
class ResourceSensorDriver final : public ISensorDriver {
public:
    bool begin() override { _status=ComponentStatus::Ready;return true; }
    ComponentStatus status() const override { return _status; }
    bool get(SensorValue &reading) override { reading=SensorValue{};return true; }
private:
    ComponentStatus _status=ComponentStatus::NotInitialized;
};
}
