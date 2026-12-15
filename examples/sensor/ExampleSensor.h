#pragma once
#include "components/core/prakiva_sensor_driver.h"

namespace prakiva {
// Copy BOTH files into your selected product's drivers/ folder, rename the class/files, then register it.
class ExampleSensor final:public ISensorDriver {
public:
    bool configure(const ComponentConfiguration &setup) override;
    bool begin() override;
    ComponentStatus status() const override {return _status;}
    bool get(SensorValue &reading) override;
    void update() override; // Optional: advance bounded hardware work between CCs.
private:
    int _pin=-1;
    String _unit;
    ComponentStatus _status=ComponentStatus::NotInitialized;
};
}
