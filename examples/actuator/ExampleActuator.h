#pragma once
#include "components/core/prakiva_actuator_driver.h"
namespace prakiva {
class ExampleActuator final:public IActuatorDriver {
public:
    bool configure(const ComponentConfiguration &setup) override;
    bool begin() override;
    ComponentStatus status() const override {return _status;}
    bool get(NumericValue &) override {return false;} // No fabricated feedback.
    bool set(const NumericValue &value) override;
private:
    ComponentStatus _status=ComponentStatus::NotInitialized;
};
}
