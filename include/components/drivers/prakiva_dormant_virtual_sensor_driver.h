#pragma once
#include "components/core/prakiva_virtual_sensor_driver.h"
#include "components/core/prakiva_component_registry.h"
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

namespace prakiva {
// Provisioned slot. A worker is created on first activation and idles when disabled.
class DormantVirtualSensorDriver final : public IVirtualSensorDriver {
public:
    ~DormantVirtualSensorDriver() override;
    bool bindInput(const char *, ISensorDriver *) override { return false; }
    bool setSelectedProtocol(const String &protocol);
    const String &selectedProtocol() const { return _selectedProtocol; }
    void setMeasurementUnit(const String &unit) override { _unit = unit.length() ? unit : "n/a"; }
    bool validateParameters(JsonObjectConst parameters) const override;
    bool applyParameters(JsonObjectConst parameters) override;
    bool validateRequest(JsonObjectConst request) const;
    bool applyRequest(JsonObjectConst request);
    bool begin() override;
    ComponentStatus status() const override { return _status; }
    bool get(SensorValue &reading) override;
private:
    static void taskEntry(void *context);
    void run();
    bool startWorkerIfNeeded();
    String _selectedProtocol, _endpointUri, _unit = "n/a";
    String _requestJson = "{}";
    ComponentRegistry *_registry = nullptr;
public:
    void bindRegistry(ComponentRegistry *registry) { _registry = registry; }
private:
    ComponentStatus _status = ComponentStatus::NotInitialized;
    SemaphoreHandle_t _mutex = nullptr;
    TaskHandle_t _task = nullptr;
    bool _begun = false;
    uint32_t _configGeneration = 0;
    bool _httpFaultActive = false;
    uint8_t _consecutiveHttpFailures = 0;
    SensorValue _latest;
};
} // namespace prakiva
