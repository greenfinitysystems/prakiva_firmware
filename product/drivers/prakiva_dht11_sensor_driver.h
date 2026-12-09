#pragma once
#include "components/core/prakiva_sensor_driver.h"

namespace prakiva {
// Two logical sensor components share one physical DHT11 acquisition/cache.
class Dht11SensorDriver final : public ISensorDriver {
public:
    explicit Dht11SensorDriver(bool humidity) : _humidity(humidity) {}
    bool configurePin(int gpio);
    bool configure(const ComponentConfiguration &setup) override;
    bool begin() override;
    ComponentStatus status() const override { return _status; }
    bool get(SensorValue &reading) override;
private:
    bool _humidity;
    int _gpio = -1;
    ComponentStatus _status = ComponentStatus::NotInitialized;
};
}
