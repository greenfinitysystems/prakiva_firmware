#pragma once
#include "components/core/prakiva_actuator_driver.h"
namespace prakiva {
class RemoteHttpActuatorDriver final : public IActuatorDriver {
public:
    void bindResource(const String &id) { _id=id; _sequence=0; _pending=false; _accepted=NumericValue{}; }
    bool begin() override { _status=ComponentStatus::Ready; return true; }
    ComponentStatus status() const override { return _status; }
    bool get(NumericValue &value) override;
    bool set(const NumericValue &value) override;
private:
    void refresh();
    String _id;
    uint32_t _sequence=0;
    bool _pending=false;
    NumericValue _accepted, _submitted;
    ComponentStatus _status=ComponentStatus::NotInitialized;
};
}
