#pragma once
#include "components/core/prakiva_virtual_sensor_driver.h"
namespace prakiva {
class DormantVirtualSensorDriver final : public IVirtualSensorDriver {
public:
    bool bindInput(const char *, ISensorDriver *) override { return false; }
    void bindResource(const String &id, const String &field) { _id=id; _field=field; }
    void setMeasurementUnit(const String &unit) override { _unit=unit; }
    bool begin() override { _status=ComponentStatus::Ready; return true; }
    ComponentStatus status() const override { return _status; }
    bool get(SensorValue &reading) override;
private:
    String _id, _field, _unit="n/a";
    ComponentStatus _status=ComponentStatus::NotInitialized;
};
}
