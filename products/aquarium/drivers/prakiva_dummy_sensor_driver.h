#pragma once
#include "components/core/prakiva_sensor_driver.h"

namespace prakiva {
// Development utility: zero-input virtual sensor. Values are simulated.
class DummySensorDriver final : public ISensorDriver {
public:
    bool configure(const ComponentConfiguration &setup) override;
    bool begin() override;
    ComponentStatus status() const override { return _status; }
    bool get(SensorValue &reading) override;
    void setMeasurementUnit(const String &unit) { _unit = unit.length() ? unit : "n/a"; }
    void configureSimulation(double value,double minimum,double maximum,bool random) { _value=value;_min=minimum;_max=maximum;_random=random; }
private:
    ComponentStatus _status = ComponentStatus::NotInitialized;
    bool _random = false;
    float _value = 0.0f, _min = 0.0f, _max = 1.0f;
    String _unit = "n/a";
};
}
