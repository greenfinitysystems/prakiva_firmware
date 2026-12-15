#pragma once
#include "components/core/prakiva_actuator_driver.h"
namespace prakiva {
class RemoteHttpActuatorDriver final : public IActuatorDriver {
public:
    void bindResource(const String &id) { _id=id; _sequence=0; _pending=false; _accepted=NumericValue{}; }
    void configure(double minimum,double maximum,bool binary,double safe) {_minimum=minimum;_maximum=maximum;_binary=binary;_safe=safe;_needsSafe=true;}
    void update() override;
    void retire(bool retiring) override {if(retiring&&!_retiring){_needsSafe=true;_lastSafeAttempt=0;} _retiring=retiring;}
    bool begin() override { _status=ComponentStatus::Ready; return true; }
    ComponentStatus status() const override { return _status; }
    bool get(NumericValue &value) override;
    bool set(const NumericValue &value) override;
    bool setSafeState() override;
    bool needsCommandRefresh() override { refresh(); return !_retiring && !_pending && !_needsSafe && _recoverCommand; }
private:
    bool submit(const NumericValue &value, bool safeCommand);
    void refresh();
    String _id;
    uint32_t _sequence=0;
    bool _pending=false;
    bool _binary=false, _needsSafe=true, _retiring=false;
    bool _recoverCommand=false;
    bool _safeRequested=false;
    double _minimum=0, _maximum=100, _safe=0;
    uint32_t _lastSafeAttempt=0;
    NumericValue _accepted, _submitted;
    ComponentStatus _status=ComponentStatus::NotInitialized;
};
}
