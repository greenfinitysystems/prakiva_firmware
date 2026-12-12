#include "core/prakiva_log.h"
#include "scripting/prakiva_procedures.h"
#include "product/prakiva_resource_manager.h"
#include "scripting/prakiva_functions.h"
#include "product/prakiva_endpoint_contract.h"
#include "core/prakiva_cycle_settings.h"
#include "core/prakiva_psram_allocator.h"
#include "scheduler/prakiva_scheduler.h"
#include "scheduler/prakiva_actuator_target.h"

#include <ArduinoJson.h>
#include <math.h>
#include <string.h>
#include <stdint.h>
#include <memory>
#include <esp_heap_caps.h>
#include <utility>

#include "core/prakiva_data_acquisition.h"
#include "core/prakiva_storage.h"
#include "core/prakiva_json.h"
#include "product/prakiva_product_runtime.h"
#include "product/prakiva_actuator_dispatcher.h"
#include "scheduler/prakiva_curve_evaluators.h"
#include "scheduler/prakiva_threshold_evaluator.h"
#include "scheduler/prakiva_policy_types.h"
#include "components/core/prakiva_actuator_driver.h"
#include "components/core/prakiva_sensor_driver.h"
#include "components/core/prakiva_actuator_driver.h"

namespace prakiva
{

Scheduler scheduler;
static std::unique_ptr<Scheduler> preparedScheduler;
void *Scheduler::operator new(size_t size,const std::nothrow_t &) noexcept {return heap_caps_malloc(size,psramFound()?MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT:MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);}
void Scheduler::operator delete(void *pointer) noexcept {heap_caps_free(pointer);}

namespace
{
AnalogCurveEvaluator analogCurveEvaluator;
BinaryCurveEvaluator binaryCurveEvaluator;
ThresholdRulesEvaluator thresholdRulesEvaluator;

// Trigger schedules observe minute transitions independently of the control cadence.
constexpr const char *CALENDAR_POLICY = "trigger";

const char *policyName(JsonVariantConst value)
{
    return value.is<const char *>() ? value.as<const char *>() : "";
}

JsonObjectConst findCurve(JsonArrayConst curves, const char *channelId)
{
    for (JsonVariantConst item : curves)
    {
        if (!item.is<JsonObjectConst>())
            continue;
        JsonObjectConst curve = item.as<JsonObjectConst>();
        if (curve["id"] == channelId)
            return curve;
    }
    return JsonObjectConst();
}
} // namespace

bool Scheduler::init()
{
    if (_initialized)
        return true;

    if (!productRuntimeReady() || !productComponentsReady() || !productCapabilityResolverReady())
    {
        PRAKIVA_LOGE("SCHEDULER", "Cannot initialise: product runtime/resolver is not ready");
        return false;
    }

    _evaluators.clear();
    if (!_evaluators.registerEvaluator(analogCurveEvaluator) ||
        !_evaluators.registerEvaluator(binaryCurveEvaluator) ||
        !_evaluators.registerEvaluator(thresholdRulesEvaluator))
    {
        PRAKIVA_LOGE("SCHEDULER", "Failed to register curve policy evaluators");
        _evaluators.clear();
        return false;
    }

    _initialized = true;
    PRAKIVA_LOGD("SCHEDULER", "Scheduler facade initialised");
    PRAKIVA_LOGD("SCHEDULER", "Curve evaluators registered: %u",
                  static_cast<unsigned>(_evaluators.count()));

    const bool policiesLoaded = reloadPolicies();
    _startupPoliciesHealthy = policiesLoaded && _rejectedPolicies == 0;
    PRAKIVA_LOGD("SCHEDULER", "Startup policy health: loaded=%u rejected=%u",
                  static_cast<unsigned>(policiesLoaded), static_cast<unsigned>(_rejectedPolicies));
    if (!policiesLoaded)
        PRAKIVA_LOGE("SCHEDULER", "policy configuration could not be loaded; no policies active");
    else if (_rejectedPolicies != 0)
        PRAKIVA_LOGW("SCHEDULER", "one or more configured policies rejected");
    PRAKIVA_LOGD("SCHEDULER", "Product-resolved actuator driver dispatch enabled (no direct GPIO writes)");
    return true;
}

bool Scheduler::reloadPolicies()
{
    if (!_initialized)
        return false;

    String configurationJson;
    uint32_t configurationTimestamp = 0;
    String errorCode, errorMessage;
    if (!loadConfigurationJson(configurationJson, configurationTimestamp, errorCode, errorMessage))
    {
        if (errorCode == "CONFIGURATION_NOT_FOUND")
        {
            PRAKIVA_LOGD("SCHEDULER", "No saved controller configuration; no curve policies active");
            return true;
        }
        PRAKIVA_LOGE("SCHEDULER", "Configuration load failed: %s (%s)",
                      errorCode.c_str(), errorMessage.c_str());
        return false;
    }

    JsonDocument configurationDoc{prakiva::psramJsonAllocator()};
    DeserializationError parseError = deserializeJson(
        configurationDoc, configurationJson,
        DeserializationOption::NestingLimit(JSON_NESTING_LIMIT));
    if (parseError)
    {
        PRAKIVA_LOGW("SCHEDULER", "Configuration JSON invalid: %s (bytes=%u, nesting_limit=%u)",
                      parseError.c_str(), static_cast<unsigned>(configurationJson.length()),
                      JSON_NESTING_LIMIT);
        return false;
    }

    String prepareError;
    if(!preparePolicies(configurationDoc.as<JsonObjectConst>(),prepareError)){PRAKIVA_LOGE("SCHEDULER", "Preparation failed: %s",prepareError.c_str());return false;}
    commitPreparedPolicies();return true;
}
bool Scheduler::preparePolicies(JsonObjectConst configuration,String &error) {
    preparedScheduler.reset(new(std::nothrow) Scheduler);
    if(!preparedScheduler){error="Scheduler allocation failed";return false;}
    if(!preparedScheduler->loadPolicies(configuration)||preparedScheduler->_rejectedPolicies){error="One or more policies could not be prepared";preparedScheduler.reset();return false;}
    return true;
}
void Scheduler::discardPreparedPolicies(){preparedScheduler.reset();}
void Scheduler::commitPreparedPolicies() {
    if(!preparedScheduler)return;
    // Only removed policies require a safe command; replacing settings never pulses
    // every unrelated output to zero. Strings move without allocating after commit.
    for(size_t i=0;i<_activePolicyCount;++i) {
        auto &old=_policies[i];bool retained=false;
        for(size_t j=0;j<preparedScheduler->_activePolicyCount;++j){auto &next=preparedScheduler->_policies[j];if(old.capabilityId==next.capabilityId&&old.channelId==next.channelId){retained=true;
            if(old.policyType=="event_control"&&next.policyType==old.policyType&&_policyDocument["policies"][old.policyDataIndex]==preparedScheduler->_policyDocument["policies"][next.policyDataIndex]){
                next.hasDesired=old.hasDesired;next.desired=old.desired;next.hasLastTarget=old.hasLastTarget;next.lastTarget=old.lastTarget;
            }
            break;}}
        if(!retained&&old.policyType!=CALENDAR_POLICY){auto channel=productCapabilityResolver().resolve(old.capabilityId.c_str(),old.channelId.c_str());auto *driver=channel.component?channel.component->asActuatorDriver():nullptr;if(channel.isOperational()&&driver)driver->setSafeState();}
    }
    using std::swap;swap(_policyDocument,preparedScheduler->_policyDocument);
    for(size_t i=0;i<MAX_ACTIVE_POLICIES;++i)_policies[i]=std::move(preparedScheduler->_policies[i]);
    _activePolicyCount=preparedScheduler->_activePolicyCount;_rejectedPolicies=0;_runtimeStates.clear();_hasEvaluated=false;
    preparedScheduler.reset();
}
bool Scheduler::loadPolicies(JsonObjectConst configurationDoc) {
    JsonArray prepared=_policyDocument["policies"].to<JsonArray>();
    JsonObjectConst appConfiguration = configurationDoc["app_configuration"].as<JsonObjectConst>();
    JsonObjectConst controls = appConfiguration["controls"].as<JsonObjectConst>();
    if (controls.isNull())
    {
        PRAKIVA_LOGD("SCHEDULER", "No app_configuration.controls document; no curve policies active");
        return true;
    }
    const auto catalogue=activeProductDefinition().document.as<JsonObjectConst>();std::string endpointError;
    if(!validateEndpointPolicies(configurationDoc,catalogue["capabilities"],endpointError)) {
        _rejectedPolicies=1;PRAKIVA_LOGW("SCHEDULER", "Endpoint policy rejected: %s",endpointError.c_str());return false;
    }

    size_t configuredCurvePolicies = 0;
    size_t rejectedPolicies = 0;

    for (JsonPairConst controlPair : controls)
    {
        const char *capabilityId = controlPair.key().c_str();
        if (!controlPair.value().is<JsonObjectConst>())
            continue;
        JsonObjectConst control = controlPair.value().as<JsonObjectConst>();
        JsonObjectConst channelPolicies = control["channelPolicies"].as<JsonObjectConst>();
        JsonArrayConst curves = control["curves"].as<JsonArrayConst>();

        for (JsonPairConst policyPair : channelPolicies)
        {
            const char *channelId = policyPair.key().c_str();
            const char *type = policyName(policyPair.value());
            const bool follow = strcmp(type, POLICY_RESOURCE_VALUE) == 0;
            const bool analog = strcmp(type, POLICY_ANALOG_CURVE) == 0;
            const bool binary = strcmp(type, POLICY_BINARY_CURVE) == 0;
            const bool manualBinary = strcmp(type, POLICY_MANUAL_BINARY) == 0;
            const bool calendar = strcmp(type, CALENDAR_POLICY) == 0;
            const bool threshold = strcmp(type, POLICY_THRESHOLD_RULES) == 0;
            const bool eventControl = strcmp(type,"event_control")==0;
            if (!analog && !binary && !manualBinary && !calendar && !threshold && !follow && !eventControl)
                continue; // Other policy evaluators are introduced in later phases.

            ++configuredCurvePolicies;
            const auto reject = [&](const char *reason) {
                ++rejectedPolicies;
                PRAKIVA_LOGW("SCHEDULER", "REJECTED %s.%s | policy=%s reason=%s",
                              capabilityId, channelId, type, reason);
            };
            if (_activePolicyCount >= MAX_ACTIVE_POLICIES)
            {
                reject("CAPACITY_EXCEEDED");
                break;
            }

            const CapabilityChannelResolution resolution =
                productCapabilityResolver().resolve(capabilityId, channelId);
            if (!resolution.isOperational() || resolution.kind != "actuator" || !resolution.component)
            {
                if (threshold) PRAKIVA_LOGW("POLICY", "%s.%s | REJECTED actuator resolution", capabilityId, channelId);
                reject("ACTUATOR_RESOLUTION");
                continue;
            }

            if (calendar && (resolution.declaredValueType != "trigger" ||
                             !resolution.component->asActuatorDriver()))
            {
                reject("INCOMPATIBLE_CALENDAR_ACTUATOR");
                continue;
            }

            double minimum = resolution.hasMinimum ? resolution.minimum : 0.0;
            double maximum = resolution.hasMaximum ? resolution.maximum : 1.0;
            if (analog && (!resolution.hasMinimum || !resolution.hasMaximum || maximum <= minimum))
            {
                reject("INVALID_ANALOG_RANGE");
                continue;
            }

            String policyJson;
            if (calendar || follow || eventControl)
            {
                JsonObjectConst inlineConfigurations = control["inlineConfigurations"].as<JsonObjectConst>();
                JsonObjectConst inlineConfiguration = inlineConfigurations[channelId].as<JsonObjectConst>();
                if (inlineConfiguration.isNull()) { reject("MISSING_CALENDAR_CONFIGURATION"); continue; }
                serializeJson(inlineConfiguration, policyJson);
            }
            else if (threshold)
            {
                JsonObjectConst inlineConfigurations = control["inlineConfigurations"].as<JsonObjectConst>();
                JsonObjectConst inlineConfiguration = inlineConfigurations[channelId].as<JsonObjectConst>();
                const String sensorId = inlineConfiguration["sensorId"] | "";
                const int separator = sensorId.lastIndexOf('.');
                if ((inlineConfiguration["resource_id"].isUnbound() && (separator <= 0 || separator >= static_cast<int>(sensorId.length()) - 1)) ||
                    (!inlineConfiguration["lowThreshold"].is<double>() &&
                     !inlineConfiguration["lowThreshold"].is<int>()) ||
                    (!inlineConfiguration["highThreshold"].is<double>() &&
                     !inlineConfiguration["highThreshold"].is<int>())) {
                    PRAKIVA_LOGW("POLICY", "%s.%s | REJECTED invalid inline configuration (sensor=%s)", capabilityId, channelId, sensorId.c_str());
                    reject("INVALID_THRESHOLD_CONFIGURATION"); continue;
                }
                JsonDocument policyDocument{prakiva::psramJsonAllocator()};
                if(inlineConfiguration["resource_id"].is<const char *>()) {
                    policyDocument["resource_id"].set(inlineConfiguration["resource_id"]);
                    policyDocument["return_field"].set(inlineConfiguration["return_field"]);
                } else {
                    const auto sensor=productCapabilityResolver().resolve(sensorId.substring(0,separator).c_str(),sensorId.substring(separator+1).c_str());
                    if(!sensor.isOperational()||sensor.kind!="sensor"||!sensor.component||!sensor.component->asSensorDriver()||sensor.componentId.isEmpty()) {reject("THRESHOLD_SENSOR_RESOLUTION");continue;}
                    policyDocument["sensorComponentId"]=sensor.componentId;
                }
                policyDocument["lowThreshold"] = inlineConfiguration["lowThreshold"];
                policyDocument["highThreshold"] = inlineConfiguration["highThreshold"];
                policyDocument["lowAction"] = inlineConfiguration["lowAction"];
                policyDocument["highAction"] = inlineConfiguration["highAction"];
                for(const char *key:{"failure_mode","failure_grace_seconds","safe_value"})if(!inlineConfiguration[key].isUnbound())policyDocument[key].set(inlineConfiguration[key]);
                serializeJson(policyDocument, policyJson);
                // Routine policy-load diagnostic disabled to keep the console quiet.

            }
            else if (manualBinary)
            {
                // A missing manualOn is safely interpreted as OFF.
                JsonObjectConst inlineConfigurations =
                    control["inlineConfigurations"].as<JsonObjectConst>();
                JsonObjectConst inlineConfiguration =
                    inlineConfigurations[channelId].as<JsonObjectConst>();
                JsonDocument policyDocument{prakiva::psramJsonAllocator()};
                policyDocument["manualOn"] = inlineConfiguration["manualOn"] == true;
                serializeJson(policyDocument, policyJson);
            }
            else
            {
                // Analogue curves live in control.curves[]. Binary curves are
                // policy-inline and live in inlineConfigurations[channelId].curve.
                JsonObjectConst curve;
                if (analog)
                    curve = findCurve(curves, channelId);
                else
                {
                    JsonObjectConst inlineConfigurations =
                        control["inlineConfigurations"].as<JsonObjectConst>();
                    JsonObjectConst inlineConfiguration =
                        inlineConfigurations[channelId].as<JsonObjectConst>();
                    curve = inlineConfiguration["curve"].as<JsonObjectConst>();
                }
                if (curve.isNull() || !curve["points"].is<JsonArrayConst>())
                {
                    reject("MISSING_CURVE_OR_POINTS");
                    continue;
                }

                JsonDocument policyDocument{prakiva::psramJsonAllocator()};
                policyDocument["minimum"] = minimum;
                policyDocument["maximum"] = maximum;
                policyDocument["points"] = curve["points"];
                if(!validateCurvePolicy(policyDocument.as<JsonVariantConst>())){reject("INVALID_CURVE");continue;}
                serializeJson(policyDocument, policyJson);
            }
            if (!policyJson.length())
            {
                reject("EMPTY_POLICY_JSON");
                continue;
            }

            RuntimePolicy &runtime = _policies[_activePolicyCount++];
            runtime.capabilityId = capabilityId;
            runtime.channelId = channelId;
            runtime.policyType = type;
            JsonDocument parsed{psramJsonAllocator()};
            if(deserializeJson(parsed,policyJson,DeserializationOption::NestingLimit(JSON_NESTING_LIMIT))){reject("POLICY_PARSE_FAILED");continue;}
            JsonObject data=prepared.add<JsonObject>();data.set(parsed.as<JsonObjectConst>());
            if(_policyDocument.overflowed()){reject("POLICY_ALLOCATION_FAILED");continue;}
            runtime.policyDataIndex=prepared.size()-1;
            runtime.used = true;
        }
    }

    // Keep routine policy inventory out of the bench-test console. The two
    // selected channels are reported once per diagnostic evaluation interval.
    PRAKIVA_LOGD("SCHEDULER", "Policy inventory: examined=%u active=%u rejected=%u",
                  static_cast<unsigned>(configuredCurvePolicies),
                  static_cast<unsigned>(_activePolicyCount),
                  static_cast<unsigned>(rejectedPolicies));
    _rejectedPolicies = rejectedPolicies;

    return true;
}

// Runs on each observed minute transition. On boot, clock recovery, or a jump
// over one or more minutes, no event is replayed.
void Scheduler::evaluateCalendarTriggers()
{
    SystemDateTimeValue dt;
    if (!copySnapshotDateTime(dt)) return;
    if (!dt.valid) { _hasObservedMinute = false; return; }
    const uint64_t minuteKey = dt.unixTimestamp / 60;
    if (!_hasObservedMinute) {
        _lastObservedMinute = minuteKey;
        _hasObservedMinute = true;
        return;
    }
    if (minuteKey == _lastObservedMinute) return;
    const bool consecutive = minuteKey == _lastObservedMinute + 1;
    _lastObservedMinute = minuteKey;
    if (!consecutive) return;

    static const char *days[] = {"mon", "tue", "wed", "thu", "fri", "sat", "sun"};
    for (size_t i = 0; i < _activePolicyCount; ++i) {
        const RuntimePolicy &policy = _policies[i];
        if (!policy.used || policy.policyType != CALENDAR_POLICY) continue;
        JsonObjectConst doc=_policyDocument["policies"][policy.policyDataIndex].as<JsonObjectConst>();
        if (doc["enabled"] != true || doc["source"] != "schedule") continue;
        JsonObjectConst schedule = doc["schedule"].as<JsonObjectConst>();
        if (schedule.isNull()) continue;
        const char *recurrence = schedule["recurrence"] | "";
        const char *time = schedule["time"] | "";
        int hh=-1, mm=-1;
        if (strlen(time) != 5 || time[2] != ':' ||
            time[0] < '0' || time[0] > '9' || time[1] < '0' || time[1] > '9' ||
            time[3] < '0' || time[3] > '9' || time[4] < '0' || time[4] > '9') continue;
        hh=(time[0]-'0')*10+time[1]-'0';
        mm=(time[3]-'0')*10+time[4]-'0';
        if (hh > 23 || mm > 59) continue;
        bool match=false;
        if (strcmp(recurrence,"hourly") == 0) match=dt.minute==mm;
        else if (dt.hour==hh && dt.minute==mm) {
            if (strcmp(recurrence,"daily") == 0) match=true;
            else if (strcmp(recurrence,"weekly") == 0 && dt.weekday>=1 && dt.weekday<=7) {
                JsonArrayConst weekdays=schedule["weekdays"].as<JsonArrayConst>();
                for (JsonVariantConst day:weekdays) if (day == days[dt.weekday-1]) { match=true; break; }
            } else if (strcmp(recurrence,"monthly") == 0) {
                const int day=schedule["dayOfMonth"] | 0;
                match=day>=1 && day<=31 && dt.day==day;
            }
        }
        if (!match) continue;
        const auto resolved=productCapabilityResolver().resolve(policy.capabilityId.c_str(),policy.channelId.c_str());
        auto *driver=resolved.isOperational() && resolved.component
            ? resolved.component->asActuatorDriver() : nullptr;
        if (!driver) continue;
        NumericValue state;
        if (!driver->get(state) || state.numericValue != "0") {
            PRAKIVA_LOGW("CALENDAR", "%s.%s | BUSY (skipped)",policy.capabilityId.c_str(),policy.channelId.c_str());
            continue;
        }
        NumericValue command;
        command.valueType = ValueType::UInt32;
        command.numericValue = "1";
        const bool accepted=dispatchActuatorCommand(resolved, command);
        PRAKIVA_LOGI("CALENDAR", "%04d-%02d-%02d %02d:%02d | %s.%s | %s",
            dt.year,dt.month,dt.day,dt.hour,dt.minute,policy.capabilityId.c_str(),
            policy.channelId.c_str(),accepted?"FIRED":"REJECTED");
    }
}

void Scheduler::step()
{
    if (!_initialized) return;
    evaluateCalendarTriggers();
    if (_activePolicyCount == 0) return;

    // The main loop remains fast for data acquisition and networking. Policy
    // evaluation for this bench test is deliberately throttled to one pass
    // at the configured controller cadence.
    const uint32_t nowMs = static_cast<uint32_t>(millis());
    const uint64_t nextImage=controlImageId();
    if(!nextImage||(_hasEvaluated&&_lastImageId==nextImage))return;
    // Scheduler runs in the acquisition owner context; avoid a large task-stack allocation.
    static SensorSnapshot snapshot;
    JsonDocument endpointImage{psramJsonAllocator()};
    if(!copyControlImage(snapshot,endpointImage))return;
    if(_hasEvaluated&&_lastImageId==snapshot.imageId)return;
    _lastImageId=snapshot.imageId;_hasEvaluated=true;
    const PolicyEvaluationContext context{snapshot, static_cast<uint64_t>(nowMs),endpointImage.as<JsonObjectConst>()};
    const SystemDateTimeValue &dt = snapshot.datetime;
    const bool timestampValid = dt.valid;
    JsonDocument events{psramJsonAllocator()};
    if(!copyEventImage(events))return;

    for (size_t i = 0; i < _activePolicyCount; ++i)
    {
        RuntimePolicy &runtime = _policies[i];
        if (!runtime.used || runtime.policyType == CALENDAR_POLICY)
            continue;

        const CapabilityChannelResolution resolved = productCapabilityResolver().resolve(
            runtime.capabilityId.c_str(), runtime.channelId.c_str());
        IActuatorDriver *driver = resolved.component ? resolved.component->asActuatorDriver() : nullptr;
        if (!resolved.isOperational() || resolved.kind != "actuator" || !driver) {
            if (runtime.policyType == POLICY_THRESHOLD_RULES) PRAKIVA_LOGD("POLICY", "%s.%s | SKIPPED actuator driver unavailable", runtime.capabilityId.c_str(), runtime.channelId.c_str());
            continue;
        }
        const String channelName = runtime.capabilityId + "." + runtime.channelId;
        // A procedure owns this channel temporarily; this is expected, not a driver failure.
        if(runtime.policyType!="event_control"&&!procedureCommandAllowed(runtime.capabilityId.c_str(),runtime.channelId.c_str(),0))continue;

        const bool manualBinary = runtime.policyType == POLICY_MANUAL_BINARY;
        JsonObjectConst policyDocument=_policyDocument["policies"][runtime.policyDataIndex].as<JsonObjectConst>();
        if (policyDocument.isNull())
        {
            PRAKIVA_LOGD("SCHEDULER", "%s | INVALID policy_json", channelName.c_str());
            runtime.hasEvaluationStatus = true;
            runtime.lastEvaluationValid = false;
            continue;
        }

        PolicyEvaluationResult result{};
        double normalizedCommand=0;
        bool failureCommand=false;
        if(runtime.policyType=="event_control") {
            const char *flip=policyDocument["flip_event"]|"",*flop=policyDocument["flop_event"]|"";
            const bool flipFired=events[flip]["valid"]==true&&events[flip]["flag"]==true;
            const bool flopFired=*flop&&events[flop]["valid"]==true&&events[flop]["flag"]==true;
            result.valid=true;
            result.hasOutcome=true;
            result.outcome=flopFired?(policyDocument["flop_value"]|0.0):flipFired?(policyDocument["flip_value"]|1.0):runtime.hasDesired?runtime.desired:(policyDocument["initial_value"]|0.0);
            if(resolved.declaredValueType=="trigger") {
                // Occurrences are never replayed after busy/rejected admission.
                if(!flipFired&&!flopFired)continue;
                NumericValue command;command.valueType=ValueType::Float64;command.numericValue=result.outcome>0?"1":"0";
                if(procedureCommandAllowed(runtime.capabilityId.c_str(),runtime.channelId.c_str(),0))dispatchActuatorCommand(resolved,command);
                continue;
            }
            runtime.desired=result.outcome;runtime.hasDesired=true;
            if(!procedureCommandAllowed(runtime.capabilityId.c_str(),runtime.channelId.c_str(),0))continue;
        }
        else if(runtime.policyType==POLICY_RESOURCE_VALUE) {
            JsonObjectConst source=policyDocument["source"];
            const char *id=source["resource_id"]|"";
            normalizedCommand=policyDocument["safe_value"]|0.0;
            if(!strncmp(id,"function:",9))readFunctionNumber(id+9,source["return_field"]|"",normalizedCommand);
            else {JsonVariantConst cached=endpointImage[id][source["return_field"]|""];if(cached.is<double>()&&!cached.is<bool>()&&isfinite(cached.as<double>()))normalizedCommand=cached.as<double>();}
            result.valid=result.hasOutcome=true;
        }
        else if (manualBinary)
        {
            result.valid = true;
            result.hasOutcome = true;
            result.outcome = policyDocument["manualOn"] == true ? 1.0f : 0.0f;
        }
        else
        {
            const IPolicyEvaluator *evaluator = _evaluators.find(runtime.policyType.c_str());
            if (!evaluator)
            {
                PRAKIVA_LOGD("SCHEDULER", "%s | evaluator_missing", channelName.c_str());
                continue;
            }
            const String stateKey = runtime.capabilityId + "." + runtime.channelId;
            EvaluatorState previousState;
            _runtimeStates.get(stateKey.c_str(), previousState);
            result = evaluator->evaluate(
                policyDocument, context, previousState);
            if (!result.valid)
            {
                if (runtime.policyType == POLICY_THRESHOLD_RULES) {
                    const char *sensorId = policyDocument["sensorComponentId"] | "";
                    const SensorSnapshotEntry *entry = nullptr;
                    for (size_t i = 0; i < snapshot.sensorCount; ++i) {
                        if (snapshot.sensors[i].componentId == sensorId) { entry = &snapshot.sensors[i]; break; }
                    }
                    if(!runtime.hasEvaluationStatus||runtime.lastEvaluationValid)PRAKIVA_LOGW("POLICY", "%s | INVALID sensor=%s found=%d read=%d valid=%d status=%d numeric=%s", channelName.c_str(), sensorId, entry != nullptr, entry ? entry->readSucceeded : 0, entry ? entry->reading.valid : 0, entry ? static_cast<int>(entry->reading.status) : -1, entry ? entry->reading.value.numericValue.c_str() : "-");
                    runtime.hasEvaluationStatus = true;
                    runtime.lastEvaluationValid = false;
                    failureCommand=inputFailureCommand(policyDocument,nowMs,runtime.inputFailure,normalizedCommand);
                    if(!failureCommand)continue;
                    result.hasOutcome=true;
                    _runtimeStates.erase(stateKey.c_str()); // Recover in the safe state until a threshold is crossed.
                }
                else {
                if ((!runtime.hasEvaluationStatus||runtime.lastEvaluationValid)&&timestampValid)
                    PRAKIVA_LOGD("SCHEDULER", "%04d-%02d-%02d %02d:%02d:%02d | %s | INVALID time_or_curve",
                                  dt.year, dt.month, dt.day, dt.hour, dt.minute, dt.second, channelName.c_str());
                else if(!runtime.hasEvaluationStatus||runtime.lastEvaluationValid)
                    PRAKIVA_LOGD("SCHEDULER", "time_invalid | %s | INVALID time_or_curve", channelName.c_str());
                runtime.hasEvaluationStatus = true;
                runtime.lastEvaluationValid = false;
                continue;
                }
            }
            if(result.valid){runtime.inputFailure=InputFailureState{};if(runtime.policyType==POLICY_THRESHOLD_RULES)_runtimeStates.set(stateKey.c_str(), result.nextState);}
        }

        auto *actuator = resolved.component->asActuatorDriver();
        bool refreshPriorCommand=false;
        if (!result.hasOutcome) {
            if(!runtime.hasLastTarget||!(actuator->needsCommandRefresh()||procedureNeedsRefresh(runtime.capabilityId.c_str(),runtime.channelId.c_str())))continue;
            normalizedCommand=runtime.lastTarget;refreshPriorCommand=true;
        }
        runtime.hasEvaluationStatus = true;
        runtime.lastEvaluationValid = !failureCommand;
        const bool binary = resolved.declaredValueType == "binary";
        double target=0;
        if(!channelCommand(runtime.policyType==POLICY_RESOURCE_VALUE||failureCommand||refreshPriorCommand?normalizedCommand:double(result.outcome),binary,target))continue;
        if (runtime.hasLastTarget && runtime.lastTarget == target && !(actuator->needsCommandRefresh()||procedureNeedsRefresh(runtime.capabilityId.c_str(),runtime.channelId.c_str())))
            continue;

        NumericValue command;
        char exact[64];snprintf(exact,sizeof(exact),"%.17g",target);command.numericValue=exact;
        command.valueType = ValueType::Float64;
        const bool applied = dispatchActuatorCommand(resolved, command);
        if (applied)
        {
            if(runtime.driverRejected)PRAKIVA_LOGI("SCHEDULER", "%s | Driver commands recovered",channelName.c_str());
            runtime.driverRejected=false;
            runtime.lastTarget = target;
            runtime.hasLastTarget = true;
            if(result.valid&&!refreshPriorCommand&&(runtime.policyType==POLICY_ANALOG_CURVE||runtime.policyType==POLICY_BINARY_CURVE)){
                const String key=runtime.capabilityId+"."+runtime.channelId;_runtimeStates.set(key.c_str(),result.nextState);
            }
        }
        if (!applied) {
            if(!runtime.driverRejected)PRAKIVA_LOGW("SCHEDULER", "%s | Driver rejected command; will retry",channelName.c_str());
            else PRAKIVA_LOGD("SCHEDULER", "%s | Driver still rejecting command",channelName.c_str());
            runtime.driverRejected=true;
        }
    }
}


// Uses the production policy evaluators with caller-owned shadow state. Never
// calls dispatch, driver update, procedure start, or reads endpoint workers.
bool Scheduler::preview(const char *capability,const char *channel,const SensorSnapshot &snapshot,JsonObjectConst image,JsonObject shadow,JsonObject trace) const {
    const RuntimePolicy *policy=nullptr;
    for(size_t i=0;i<_activePolicyCount;++i)if(_policies[i].capabilityId==capability&&_policies[i].channelId==channel){policy=&_policies[i];break;}
    trace["delivery"]="PREVIEW_ONLY";
    if(!policy){trace["valid"]=false;trace["error"]="No active policy on this channel";return true;}
    const auto &r=*policy;JsonObjectConst settings=_policyDocument["policies"][r.policyDataIndex];
    trace["policy"]=r.policyType;trace["settings"].set(settings);
    JsonObject inputs=trace["inputs"].to<JsonObject>();
    auto resolved=productCapabilityResolver().resolve(capability,channel);
    trace["component_id"]=resolved.componentId;trace["value_type"]=resolved.declaredValueType;
    if(!resolved.isOperational()){trace["valid"]=false;trace["error"]="Destination unavailable";return true;}
    if(!shadow["initialized"].as<bool>()){
        shadow["initialized"]=true;shadow["has_desired"]=r.hasDesired;shadow["desired"]=r.desired;
        shadow["failure_active"]=r.inputFailure.failing;shadow["failure_since"]=r.inputFailure.since;
        EvaluatorState old;const String key=r.capabilityId+"."+r.channelId;_runtimeStates.get(key.c_str(),old);
        shadow["version"]=old.version;shadow["size"]=old.size;
        for(size_t n=0;n<old.size;++n)shadow["bytes"][n]=old.bytes[n];
    }
    PolicyEvaluationResult result;bool safe=false;double command=0;
    const PolicyEvaluationContext context{snapshot,snapshot.monotonicMilliseconds,image["resources"].as<JsonObjectConst>()};
    if(r.policyType=="event_control"){
        const char *flip=settings["flip_event"]|"",*flop=settings["flop_event"]|"";
        inputs[flip].set(image["events"][flip]);if(*flop)inputs[flop].set(image["events"][flop]);
        const bool on=image["events"][flip]["valid"]==true&&image["events"][flip]["flag"]==true;
        const bool off=*flop&&image["events"][flop]["valid"]==true&&image["events"][flop]["flag"]==true;
        inputs["previous_desired"]=shadow["has_desired"]==true?shadow["desired"].as<double>():settings["initial_value"].as<double>();
        result.valid=true;result.hasOutcome=resolved.declaredValueType!="trigger"||on||off;
        result.outcome=off?(settings["flop_value"]|0.0):on?(settings["flip_value"]|1.0):inputs["previous_desired"].as<double>();
        trace["reason"]=off?"Flop event fired (takes precedence)":on?"Flip event fired":"No event fired; retain desired command";
        if(resolved.declaredValueType!="trigger"){shadow["desired"]=result.outcome;shadow["has_desired"]=true;}
    }else if(r.policyType==POLICY_RESOURCE_VALUE){
        JsonObjectConst source=settings["source"];const char *id=source["resource_id"]|"",*field=source["return_field"]|"";
        JsonVariantConst v=!strncmp(id,"function:",9)?image["functions"][id+9][field]:image["resources"][id][field];
        inputs[id][field].set(v);safe=!v.is<double>()||v.is<bool>()||!isfinite(v.as<double>());
        command=safe?(settings["safe_value"]|0.0):v.as<double>();result.valid=result.hasOutcome=true;
        result.outcome=command;trace["reason"]=safe?"Source unavailable; configured safe fallback":"Source value selected";
    }else if(r.policyType==POLICY_MANUAL_BINARY){
        inputs["manual_on"].set(settings["manualOn"]);result.valid=result.hasOutcome=true;result.outcome=settings["manualOn"]==true?1:0;
    }else if(r.policyType==CALENDAR_POLICY){
        trace["valid"]=false;trace["error"]="Legacy calendar policy preview is unavailable; use a schedule event";return true;
    }else{
        const auto *evaluator=_evaluators.find(r.policyType.c_str());
        if(!evaluator){trace["valid"]=false;trace["error"]="Policy evaluator unavailable";return true;}
        EvaluatorState prior;prior.version=shadow["version"]|0U;prior.size=std::min<size_t>(shadow["size"]|0U,sizeof(prior.bytes));
        for(size_t n=0;n<prior.size;++n)prior.bytes[n]=shadow["bytes"][n]|0U;
        if(r.policyType==POLICY_THRESHOLD_RULES){const char *id=settings["sensorComponentId"]|"";if(*id)inputs[id].set(image["sensors"][id]);else inputs["source"].set(image["resources"][settings["resource_id"].as<const char*>()]);}
        else inputs["clock"].set(image["clock"]);
        result=evaluator->evaluate(settings,context,prior);
        if(!result.valid&&r.policyType==POLICY_THRESHOLD_RULES){
            InputFailureState failure;failure.failing=shadow["failure_active"]|false;failure.since=shadow["failure_since"]|uint64_t(0);
            safe=inputFailureCommand(settings,snapshot.monotonicMilliseconds,failure,command);
            shadow["failure_active"]=failure.failing;shadow["failure_since"]=failure.since;
            if(safe){result.hasOutcome=true;result.outcome=command;shadow["version"]=0;shadow["size"]=0;}
            trace["reason"]=safe?"Invalid input; safe fallback due":"Invalid input; hold / failure grace not elapsed";
        }
        if(result.valid){shadow["failure_active"]=false;shadow["version"]=result.nextState.version;shadow["size"]=result.nextState.size;for(size_t n=0;n<result.nextState.size;++n)shadow["bytes"][n]=result.nextState.bytes[n];}
    }
    trace["valid"]=result.valid;trace["has_command"]=result.hasOutcome;trace["safe_fallback"]=safe;
    if(!result.valid&&!safe)trace["error"]="Input unavailable or policy cannot evaluate";
    if(result.hasOutcome){
        double normalized=0;channelCommand(result.outcome,resolved.declaredValueType=="binary"||resolved.declaredValueType=="trigger",normalized);
        trace["outputs"]["calculated"]=result.outcome;trace["outputs"]["command"]=normalized;
        double physical=normalized;if(resolved.declaredValueType!="trigger")actuatorTarget(normalized,resolved.hasMinimum?resolved.minimum:0,resolved.hasMaximum?resolved.maximum:1,resolved.declaredValueType=="binary",physical);
        trace["outputs"]["destination_value"]=physical;
    }
    return true;
}

bool Scheduler::ready() const { return _initialized; }
size_t Scheduler::activePolicyCount() const { return _activePolicyCount; }

} // namespace prakiva
