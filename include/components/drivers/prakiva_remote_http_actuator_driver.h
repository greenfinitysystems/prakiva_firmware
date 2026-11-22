#pragma once
#include "components/core/prakiva_actuator_driver.h"
#include "components/core/prakiva_component_registry.h"
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

namespace prakiva {
// Numeric remote actuator. HTTP is dispatched by a worker, never the scheduler loop.
class RemoteHttpActuatorDriver final : public IActuatorDriver {
public:
    ~RemoteHttpActuatorDriver() override;
    bool begin() override;
    ComponentStatus status() const override { return _status; }
    bool get(NumericValue &value) override;
    bool set(const NumericValue &value) override;
    bool configure(const String &protocol, const String &endpoint,
                   const String &requestJson, const String &commandField,
                   ComponentRegistry *registry);
    // Completion status refers to HTTP acknowledgement, not physical execution.
    bool lastRequestCompleted(bool &succeeded, int &httpCode);
private:
    static void taskEntry(void *context);
    void run();
    SemaphoreHandle_t _mutex = nullptr;
    TaskHandle_t _task = nullptr;
    ComponentStatus _status = ComponentStatus::NotInitialized;
    ComponentRegistry *_registry = nullptr;
    String _protocol, _endpoint, _requestJson = "{}", _commandField = "command";
    NumericValue _lastAccepted;
    NumericValue _pending;
    bool _hasAccepted = false, _pendingReady = false, _busy = false;
    bool _completed = false, _succeeded = false;
    bool _httpFaultActive = false;
    uint8_t _consecutiveHttpFailures = 0;
    int _httpCode = -1;
    uint32_t _lastAttemptMs = 0;
    bool _hasAttempted = false;
};
} // namespace prakiva
