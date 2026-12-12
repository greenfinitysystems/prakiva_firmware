#pragma once

#include <Arduino.h>
#include <stddef.h>
#include <stdint.h>
#include <ArduinoJson.h>
#include <new>

#include "scheduler/prakiva_evaluator_registry.h"
#include "scheduler/prakiva_policy_state_store.h"
#include "scheduler/prakiva_policy_failure.h"
#include "core/prakiva_psram_allocator.h"

namespace prakiva
{

// Policy evaluation and dispatch through product-resolved actuator drivers.
class Scheduler
{
public:
    static void *operator new(size_t size,const std::nothrow_t &) noexcept;
    static void operator delete(void *pointer) noexcept;
    bool init();
    bool reloadPolicies();
    bool preparePolicies(JsonObjectConst configuration, String &error);
    void commitPreparedPolicies();
    void discardPreparedPolicies();
    void step();
    bool ready() const;
    bool startupPoliciesHealthy() const { return _startupPoliciesHealthy; }
    size_t activePolicyCount() const;
    bool preview(const char *capability,const char *channel,const SensorSnapshot &snapshot,JsonObjectConst image,JsonObject state,JsonObject trace) const;
    void resumeAfterDebug(){_hasEvaluated=false;_hasObservedMinute=false;}

private:
    bool loadPolicies(JsonObjectConst configuration);
    struct RuntimePolicy
    {
        String capabilityId;
        String channelId;
        String policyType;
        size_t policyDataIndex=0;
        bool lastEvaluationValid = false;
        bool hasEvaluationStatus = false;
        bool used = false;
        bool hasLastTarget = false;
        bool driverRejected = false;
        double lastTarget = 0;
        bool hasDesired=false;
        double desired=0;
        InputFailureState inputFailure;
    };

    static constexpr size_t MAX_ACTIVE_POLICIES = 64;
    bool _initialized = false;
    bool _startupPoliciesHealthy = false;
    size_t _rejectedPolicies = 0;
    size_t _activePolicyCount = 0;
    RuntimePolicy _policies[MAX_ACTIVE_POLICIES];
    JsonDocument _policyDocument{psramJsonAllocator()};
    PolicyEvaluatorRegistry _evaluators;
    PolicyRuntimeStateStore _runtimeStates;
    uint64_t _lastImageId = 0;
    bool _hasEvaluated = false;
    bool _hasObservedMinute = false;
    uint64_t _lastObservedMinute = 0;
    void evaluateCalendarTriggers();
};

extern Scheduler scheduler;

} // namespace prakiva
