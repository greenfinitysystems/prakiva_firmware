#pragma once
#include "components/core/prakiva_actuator_driver.h"
namespace prakiva {
class PwmActuatorDriver final : public IActuatorDriver {
public:
    // Must be called by product-resource binding before begin().
    bool configure(const ComponentConfiguration &setup) override;
    void retire(bool value) override {_retiring=value;}
    bool setSafeState() override;
    bool configurePin(int gpio);
    bool begin() override;
    ComponentStatus status() const override { return _status; }
    bool get(NumericValue &value) override;
    bool set(const NumericValue &value) override;
private:
    int _gpio = -1;
    double _percent=0,_minimum=0,_maximum=100,_safe=0;
    unsigned _frequency=5000;bool _retiring=false;
    ComponentStatus _status = ComponentStatus::NotInitialized;
};
}
