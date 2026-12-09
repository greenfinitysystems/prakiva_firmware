#include "scheduler/prakiva_threshold_evaluator.h"
#include "scheduler/prakiva_policy_types.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
namespace prakiva {
namespace {
struct ThresholdState { uint8_t known; uint8_t on; };
bool readNumber(JsonVariantConst value, double &number) {
    if (!value.is<float>() && !value.is<double>() && !value.is<int>() &&
        !value.is<long>() && !value.is<unsigned int>()) return false;
    number = value.as<double>();
    return isfinite(number);
}
}
PolicyEvaluationResult ThresholdRulesEvaluator::evaluate(
    JsonVariantConst policyData, const PolicyEvaluationContext &context,
    const EvaluatorState &previousState) const {
    PolicyEvaluationResult result{};
    JsonObjectConst policy = policyData.as<JsonObjectConst>();
    if (policy.isNull()) return result;
    const char *componentId = policy["sensorComponentId"] | "";
    const char *lowAction = policy["lowAction"] | "";
    const char *highAction = policy["highAction"] | "";
    double low, high;
    const char *resourceId=policy["resource_id"]|"";
    if ((!*componentId && !*resourceId) || !readNumber(policy["lowThreshold"], low) ||
        !readNumber(policy["highThreshold"], high) || !(low < high) ||
        (strcmp(lowAction,"on") && strcmp(lowAction,"off")) ||
        (strcmp(highAction,"on") && strcmp(highAction,"off"))) return result;
    double reading=0;
    if(*resourceId) {
        JsonVariantConst cached=context.endpoints[resourceId][policy["return_field"]|""];
        if(cached.is<bool>())reading=cached.as<bool>()?1.0:0.0;
        else if(!readNumber(cached,reading))return result;
    } else {
    const SensorSnapshotEntry *entry = nullptr;
    for (size_t i=0; i<context.inputs.sensorCount; ++i)
        if (context.inputs.sensors[i].componentId == componentId) {
            entry = &context.inputs.sensors[i]; break;
        }
    // Invalid/stale readings never generate a new command. Keep prior state.
    if (!entry || !entry->readSucceeded || !entry->reading.valid ||
        entry->reading.status != MeasurementStatus::Ok ||
        !entry->reading.value.isValid()) return result;
    const String &raw = entry->reading.value.numericValue;
    const char *begin = raw.c_str();
    char *end = nullptr;
    reading = strtod(begin, &end);
    if (end == begin || !end || *end != '\0' || !isfinite(reading)) return result;
    }
    ThresholdState state{};
    if (previousState.version == 1 && previousState.size == sizeof(state))
        memcpy(&state, previousState.bytes, sizeof(state));
    if (reading <= low) { state.known=1; state.on = strcmp(lowAction,"on")==0; }
    else if (reading >= high) { state.known=1; state.on = strcmp(highAction,"on")==0; }
    result.valid = true;
    result.hasOutcome = state.known != 0;
    result.outcome = state.on ? 1.0f : 0.0f;
    result.nextState.version = 1;
    result.nextState.size = sizeof(state);
    memcpy(result.nextState.bytes, &state, sizeof(state));
    return result;
}
}
