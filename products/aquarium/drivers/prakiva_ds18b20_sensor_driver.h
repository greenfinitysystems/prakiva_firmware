#pragma once
#include "components/core/prakiva_sensor_driver.h"
#include <OneWire.h>
#include <DallasTemperature.h>

namespace prakiva {
class Ds18b20SensorDriver final : public ISensorDriver {
public:
    bool configurePin(int gpio);
    bool configure(const ComponentConfiguration &setup) override;
    bool begin() override;
    ComponentStatus status() const override { return _status; }
    bool get(SensorValue &reading) override;
    void update() override;
private:
    int _gpio = -1;
    ComponentStatus _status = ComponentStatus::NotInitialized;
    OneWire *_wire = nullptr;
    DallasTemperature *_bus = nullptr;
    DeviceAddress _address = {};
    bool _probePresent = false;
    bool _valid = false;
    float _temperature = 0.0f;
    uint32_t _conversionStarted = 0;
    uint32_t _lastFinished = 0;
    bool _converting = false;
    bool _hasFinished = false;
    void startConversion(uint32_t now);
};
}
