#pragma once
#include "components/core/prakiva_virtual_sensor_driver.h"
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

namespace prakiva {
// HTTP is an implementation detail below the existing sensor contract.
class HttpSensorDriver final : public IVirtualSensorDriver {
public:
    ~HttpSensorDriver() override;
    bool configure(const String &url, uint32_t intervalMs);
    bool bindInput(const char *, ISensorDriver *) override { return false; }
    bool validateParameters(JsonObjectConst parameters) const override;
    bool applyParameters(JsonObjectConst parameters) override;
    void setMeasurementUnit(const String &unit) override { _unit = unit.length() ? unit : "n/a"; }
    bool begin() override;
    ComponentStatus status() const override { return _status; }
    bool get(SensorValue &reading) override;
private:
    static void taskEntry(void *argument);
    void run();
    String _url;
    double _a = 12.5, _b = 7.3;
    String _unit = "n/a";
    uint32_t _intervalMs = 5000;
    ComponentStatus _status = ComponentStatus::NotInitialized;
    SemaphoreHandle_t _mutex = nullptr;
    TaskHandle_t _task = nullptr;
    SensorValue _latest;
};
}
