#pragma once
#include "components/core/prakiva_sensor_driver.h"

namespace prakiva {
// Two-point calibration voltages are measured at the MCU pin, after any divider.
class PhSensorDriver final : public ISensorDriver {
public:
    bool configure(const ComponentConfiguration &setup) override;
    bool begin() override;
    ComponentStatus status() const override { return _status; }
    bool get(SensorValue &reading) override;
private:
    int _gpio = -1;
    bool _calibrated = false;
    double _mv1 = 0, _mv2 = 0, _ph1 = 7, _ph2 = 4;
    ComponentStatus _status = ComponentStatus::NotInitialized;
};
}
