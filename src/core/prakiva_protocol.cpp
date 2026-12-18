#include "core/prakiva_recovery.h"
#include "core/prakiva_build_manifest.h"
#include "core/prakiva_log.h"
#include "core/prakiva_debug.h"
#include "transports/prakiva_endpoint_transport.h"
#include "scripting/prakiva_procedures.h"
#include "product/prakiva_channel_contract.h"
#include "product/prakiva_endpoint_contract.h"
#include "product/prakiva_user_components.h"
#include "scripting/prakiva_sensor_source_migration.h"
#include "core/prakiva_psram_allocator.h"
#include "scripting/prakiva_functions.h"
#include "core/prakiva_cycle_settings.h"
#include "core/prakiva_network_monitor.h"
#include "core/prakiva_reboot.h"
#include "core/prakiva_protocol.h"
#include "core/prakiva_system_diagnostics.h"

#include <ArduinoJson.h>
#include <WiFi.h>
#include <esp_system.h>
#if __has_include(<esp_mac.h>)
#include <esp_mac.h>
#endif
#include <freertos/FreeRTOS.h>

#include "core/prakiva_config.h"
#include "core/prakiva_device.h"
#include "core/prakiva_ota.h"
#include "core/prakiva_identity.h"
#include "core/prakiva_wifi.h"
#include "core/prakiva_time.h"
#include "core/prakiva_storage.h"
#include "core/prakiva_json.h"
#include "core/prakiva_configuration_response.h"
#include "core/prakiva_history.h"
#include "core/prakiva_alerts.h"
#include "core/prakiva_boot_log.h"
#include "core/prakiva_calibration_service.h"
#include "core/prakiva_data_acquisition.h"
#include <cstring>

#include "product/prakiva_product_runtime.h"
#include "product/prakiva_resource_manager.h"
#include "components/core/prakiva_actuator_driver.h"
#include "product/prakiva_capability_resolver.h"
#include "product/prakiva_capability_operations.h"
#include "product/prakiva_actuator_dispatcher.h"
#include "scheduler/prakiva_scheduler.h"
#include "scheduler/prakiva_policy_types.h"

namespace prakiva
{
    namespace
    {

        constexpr char PROTOCOL_VERSION[] = "0.1";
        // The app editor document (curves, policies and profiles) is stored in app_configuration.
        // Allow room for the complete JSON envelope while retaining a bounded request size.
        constexpr size_t MAX_REQUEST_BYTES = 64 * 1024;

        String makeErrorResponse(const String &requestId, const char *errorCode, const char *message)
        {
            JsonDocument response{prakiva::psramJsonAllocator()};
            response["request_id"] = requestId;
            response["protocol_version"] = PROTOCOL_VERSION;
            response["status"] = "error";

            JsonObject error = response["error"].to<JsonObject>();
            error["code"] = errorCode;
            error["message"] = message;

            String output;
            serializeJson(response, output);
            return output;
        }

        void appendStationMac(JsonObject target)
        {
            uint8_t mac[6] = {};
            if (esp_read_mac(mac, ESP_MAC_WIFI_STA) != ESP_OK) return;
            char text[18];
            snprintf(text, sizeof(text), "%02X:%02X:%02X:%02X:%02X:%02X",
                     mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
            target["mac_address"] = String(text);
        }

        String makeDeviceInfoResponse(const String &requestId)
        {
            const DeviceInfo &device = getDeviceInfo();

            JsonDocument response{prakiva::psramJsonAllocator()};
            response["request_id"] = requestId;
            response["protocol_version"] = PROTOCOL_VERSION;
            response["status"] = "ok";

            JsonObject data = response["data"].to<JsonObject>();
            data["device_id"] = getDeviceId();
            data["recovery_active"] = recoveryActive();
            data["product"] = device.productName;
            data["firmware_version"] = device.firmwareVersion;
            data["firmware_build"] = device.firmwareBuild;
            data["product_version"] = device.productVersion ? device.productVersion : "";
            data["hardware_family"] = device.hardwareFamily;
            appendStationMac(data);

            String output;
            serializeJson(response, output);
            return output;
        }

        String makeCapabilitiesResponse(const String &requestId)
        {
            if (!productRuntimeReady())
                return makeErrorResponse(requestId, "PRODUCT_NOT_READY", "The product runtime is not initialized.");

            const DeviceInfo &device = getDeviceInfo();
            const auto capabilityProjection=activeProductDefinition().document.as<JsonObjectConst>();
            if (!capabilityProjection["capabilities"].is<JsonArrayConst>())
                return makeErrorResponse(requestId, "CAPABILITIES_UNAVAILABLE", "The canonical product definition is unavailable.");

            JsonDocument response{prakiva::psramJsonAllocator()};
            response["request_id"] = requestId;
            response["protocol_version"] = PROTOCOL_VERSION;
            response["status"] = "ok";

            JsonObject data = response["data"].to<JsonObject>();
            data["device_id"] = getDeviceId();

            JsonObject controller = data["controller"].to<JsonObject>();
            controller["product"] = device.productName;
            controller["firmware_version"] = device.firmwareVersion;
            controller["firmware_build"] = device.firmwareBuild;
            controller["product_version"] = device.productVersion ? device.productVersion : "";
            controller["hardware_family"] = device.hardwareFamily;
            appendStationMac(controller);
            controller["flash_mb"] = 16;
            controller["psram_mb"] = 8;

            JsonArray interfaces = data["interfaces"].to<JsonArray>();
            interfaces.add("http_json_api");
            interfaces.add("udp_discovery");
            interfaces.add("wifi_ap_sta");
            interfaces.add("owner_authentication");
            interfaces.add("rtc_time");
            interfaces.add("ntp_time_sync");
            interfaces.add("persistent_json_configuration");

            JsonObject operations = data["operations"].to<JsonObject>();
            operations["get_capabilities"] = true;
            operations["get_system_diagnostics"] = true;
            for(const char *op:{"enter_debug","exit_debug","get_debug","debug_heartbeat","debug_acquire","debug_override","debug_reset","debug_evaluate","debug_fetch"})operations[op]=true;
            data["debug_contract_version"]=1;data["debug_capabilities"]["phased_workflow"]=true;data["debug_capabilities"]["recalculate"]=true;data["debug_capabilities"]["call_endpoint"]=true;
            operations["get_functions"] = true;
            operations["get_procedures"] = true;
            operations["get_events"] = true;
            data["event_capabilities"]["contract_version"]=2;
            data["event_capabilities"]["max_schedule_conditions"]=16;
            data["event_capabilities"]["max_instances"]=24;
            operations["start_procedure"] = true;
            operations["cancel_procedure"] = true;
            operations["prepare_configuration"] = true;
            for(const char *op:{"get_recovery_status","export_recovery_configuration","repair_configuration"})operations[op]=true;
            data["recovery_contract_version"]=1;
            appendEndpointTransportCapabilities(data);
            operations["get_resources"] = true;
            operations["get_resource"] = true;
            operations["invoke_resource"] = true;
            operations["get_ota_status"] = true;
            operations["begin_ota"] = true;
            operations["finish_ota"] = true;
            operations["commit_ota"] = true;
            operations["abort_ota"] = true;
            operations["factory_reset_controller"] = true;
            operations["change_owner_password"] = true;
            operations["get_authentication_result"] = true;
            data["authentication_contract_version"]=2;
            operations["invoke_actuator"] = true;
            data["endpoint_contract_version"] = ENDPOINT_CONTRACT_VERSION;
            data["channel_command_version"] = CHANNEL_COMMAND_VERSION;
            data["configuration_contract_version"]=2;
            data["configuration_limits"]["max_record_bytes"]=MAX_CONFIGURATION_RECORD_BYTES;
            data["configuration_limits"]["max_request_bytes"]=65536;
            operations["get_alerts"] = true;
            operations["get_last_boot_log"] = true;
            operations["get_system_timing"] = true;
            operations["set_system_timing"] = true;
            operations["get_network_monitor"] = true;
            operations["set_network_monitor"] = true;
            operations["acknowledge_alerts"] = true;
            operations["get_actuator_execution_state"] = true;
            operations["get_capability"] = true;
            operations["get_sensor_history"] = true;
            operations["get_sensor_calibration"] = true;
            operations["set_sensor_calibration"] = true;
            operations["clear_sensor_calibration"] = true;
            operations["set_capability"] = true;
            operations["set_configuration"] = true;
            operations["get_configuration"] = true;
            operations["get_timestamp"] = true;
            operations["get_time_status"] = true;
            operations["sync_time_phone"] = true;
            operations["sync_time_ntp"] = true;

            data["capabilities"].set(capabilityProjection["capabilities"]);
            data["user_component_capabilities"].set(capabilityProjection["user_component_capabilities"]);
            appendFunctionCapabilities(data["function_capabilities"].to<JsonObject>());
            if (capabilityProjection["user_resource_capabilities"].is<JsonObjectConst>())
                data["user_resource_capabilities"].set(capabilityProjection["user_resource_capabilities"]);
            JsonDocument build{psramJsonAllocator()};if(!deserializeJson(build,BUILD_MANIFEST))data["build"].set(build);
            data["product_contract_version"] = 3;
            for (const char *key : {"specification", "resources", "services", "components", "procedures", "hardware_capabilities"}) data[key].set(capabilityProjection[key]);

            String output;
            serializeJson(response, output);
            return output;
        }

        // Resolve the public sensor channel and its declared measurement bounds.
        // Parameter-editor min/max values must never be used as sensor bounds.
        bool isNumericCalibrationValue(JsonVariantConst value) {
            return value.is<double>() || value.is<float>() ||
                   value.is<int>() || value.is<unsigned int>() ||
                   value.is<long>() || value.is<unsigned long>();
        }

        bool resolveCalibrationSensor(const JsonDocument &request, String &componentId,
                                      double &minimum, double &maximum, String &error) {
            if(!request["capability_id"].is<const char *>() || !request["channel_id"].is<const char *>()) {
                error="capability_id and channel_id are required";return false;
            }
            const String cap=request["capability_id"].as<String>();
            const String channel=request["channel_id"].as<String>();
            if(cap.isEmpty() || channel.isEmpty() || cap.length()>64 || channel.length()>64 ||
               !productCapabilityResolverReady()) {error="Invalid sensor reference";return false;}
            const auto resolution=productCapabilityResolver().resolve(cap.c_str(),channel.c_str());
            if(resolution.kind!="sensor" || !resolution.isOperational()) {error="Sensor is not operational";return false;}
            componentId=resolution.componentId;
            const auto projection=activeProductDefinition().document.as<JsonObjectConst>();
            for(JsonObjectConst item:projection["capabilities"].as<JsonArrayConst>()) {
                if(item["id"].as<String>()!=cap) continue;
                for(JsonObjectConst ch:item["channels"].as<JsonArrayConst>()) {
                    if(ch["id"].as<String>()!=channel) continue;
                    if(!isNumericCalibrationValue(ch["min"]) || !isNumericCalibrationValue(ch["max"])) break;
                    minimum=ch["min"].as<double>();maximum=ch["max"].as<double>();
                    if(isfinite(minimum) && isfinite(maximum) && maximum>minimum) return true;
                }
            }
            error="Sensor measurement limits are not declared";return false;
        }

        String makeCalibrationResponse(const String &requestId, const JsonDocument &request,
                                       const String &operation) {
            String componentId,error;
            double minimum=0,maximum=0;
            if(!resolveCalibrationSensor(request,componentId,minimum,maximum,error))
                return makeErrorResponse(requestId,"INVALID_CALIBRATION_SENSOR",error.c_str());
            if(operation=="set_sensor_calibration") {
                if(!isStorageReady()) return makeErrorResponse(requestId,"STORAGE_NOT_READY","LittleFS unavailable");
                JsonArrayConst points=request["points"].as<JsonArrayConst>();
                if(!calibration.set(componentId,minimum,maximum,points,error))
                    return makeErrorResponse(requestId,"INVALID_CALIBRATION",error.c_str());
            } else if(operation=="clear_sensor_calibration") {
                if(!isStorageReady()) return makeErrorResponse(requestId,"STORAGE_NOT_READY","LittleFS unavailable");
                if(!calibration.clear(componentId,error))
                    return makeErrorResponse(requestId,"CALIBRATION_STORAGE_FAILED",error.c_str());
            }
            JsonDocument response{prakiva::psramJsonAllocator()};
            response["request_id"]=requestId;
            response["protocol_version"]=PROTOCOL_VERSION;
            response["status"]="ok";
            JsonObject data=response["data"].to<JsonObject>();
            if(!calibration.get(componentId,data,error))
                return makeErrorResponse(requestId,"CALIBRATION_UNAVAILABLE",error.c_str());
            data["capability_id"]=request["capability_id"].as<String>();
            data["channel_id"]=request["channel_id"].as<String>();
            data["minimum"]=minimum;data["maximum"]=maximum;
            SensorSnapshotEntry snapshotCopy;
            const SensorSnapshotEntry *snapshot = copySensorSnapshotEntry(componentId.c_str(), snapshotCopy) ? &snapshotCopy : nullptr;
            if(snapshot && snapshot->rawReading.valid) {
                data["raw_value"]=snapshot->rawReading.value.numericValue;
                data["calibrated_value"]=snapshot->reading.value.numericValue;
            }
            String output;serializeJson(response,output);return output;
        }

        String makeGetSensorHistoryResponse(const String &requestId, const JsonDocument &request)
        {
            JsonVariantConst capabilityIdValue=request["capability_id"];
            JsonVariantConst channelIdValue=request["channel_id"];
            if(!capabilityIdValue.is<const char *>() || !channelIdValue.is<const char *>())
                return makeErrorResponse(requestId,"INVALID_REQUEST","capability_id and channel_id must be strings.");
            const String capabilityId=capabilityIdValue.as<String>();
            const String channelId=channelIdValue.as<String>();
            size_t limit=request["limit"].is<unsigned int>() ? request["limit"].as<unsigned int>() : 288;
            if(capabilityId.isEmpty() || channelId.isEmpty() || capabilityId.length()>64 || channelId.length()>64 || limit>288)
                return makeErrorResponse(requestId,"INVALID_REQUEST","Invalid sensor identifiers or history limit (maximum 288).");
            if(!productCapabilityResolverReady())
                return makeErrorResponse(requestId,"CAPABILITY_RUNTIME_NOT_READY","The capability resolver is not initialized.");
            const CapabilityChannelResolution resolution=productCapabilityResolver().resolve(capabilityId.c_str(),channelId.c_str());
            if(resolution.status==CapabilityResolutionStatus::NotFound || resolution.kind!="sensor")
                return makeErrorResponse(requestId,"SENSOR_CAPABILITY_NOT_FOUND","The requested public sensor channel was not found.");
            if(!resolution.isOperational())
                return makeErrorResponse(requestId,"SENSOR_NOT_OPERATIONAL","The requested sensor is not operational.");
            JsonDocument response{prakiva::psramJsonAllocator()};
            response["request_id"]=requestId; response["protocol_version"]=PROTOCOL_VERSION; response["status"]="ok";
            JsonObject data=response["data"].to<JsonObject>();
            data["capability_id"]=capabilityId; data["channel_id"]=channelId;
            data["component_id"]=resolution.componentId;
            JsonArray points=data["points"].to<JsonArray>();
            if(!history.appendSensorHistory(resolution.componentId.c_str(),limit,points))
                return makeErrorResponse(requestId,"HISTORY_UNAVAILABLE","History is not available for the requested sensor.");
            String output; serializeJson(response,output); return output;
        }

        String makeGetCapabilityResponse(const String &requestId, const JsonDocument &request)
        {
            JsonVariantConst capabilityIdValue = request["capability_id"];
            JsonVariantConst channelIdValue = request["channel_id"];
            if (!capabilityIdValue.is<const char *>() || !channelIdValue.is<const char *>())
                return makeErrorResponse(requestId, "INVALID_REQUEST", "capability_id and channel_id must be strings.");

            const String capabilityId = capabilityIdValue.as<String>();
            const String channelId = channelIdValue.as<String>();
            if (capabilityId.isEmpty() || capabilityId.length() > 64 ||
                channelId.isEmpty() || channelId.length() > 64)
                return makeErrorResponse(requestId, "INVALID_REQUEST", "capability_id and channel_id must contain 1 to 64 characters.");

            const CapabilityReadResult result = readCapabilityChannel(
                capabilityId.c_str(), channelId.c_str());

            switch (result.status)
            {
            case CapabilityOperationStatus::ResolverNotReady:
                return makeErrorResponse(requestId, "CAPABILITY_RUNTIME_NOT_READY", "The capability resolver is not initialized.");
            case CapabilityOperationStatus::NotFound:
                return makeErrorResponse(requestId, "CAPABILITY_NOT_FOUND", "The requested capability channel is not declared.");
            case CapabilityOperationStatus::NotOperational:
                return makeErrorResponse(requestId, "CAPABILITY_NOT_OPERATIONAL", "The requested capability channel is not operational.");
            case CapabilityOperationStatus::InterfaceMismatch:
                return makeErrorResponse(requestId, "CAPABILITY_INTERFACE_MISMATCH", "The component does not implement the interface required by its capability kind.");
            // These statuses are write-specific. Keep the GET switch exhaustive
            // so future enum additions cannot silently bypass error handling.
            case CapabilityOperationStatus::NotActuator:
            case CapabilityOperationStatus::InvalidValue:
            case CapabilityOperationStatus::OutOfRange:
            case CapabilityOperationStatus::DriverRejected:
                return makeErrorResponse(requestId, "INTERNAL_ERROR",
                    "An actuator-write status was returned while processing a capability read.");
            case CapabilityOperationStatus::Ok:
                break;
            }

            JsonDocument response{prakiva::psramJsonAllocator()};
            response["request_id"] = requestId;
            response["protocol_version"] = PROTOCOL_VERSION;
            response["status"] = "ok";
            JsonObject data = response["data"].to<JsonObject>();
            data["capability_id"] = capabilityId;
            data["channel_id"] = channelId;
            data["kind"] = result.kind;
            data["available"] = result.available;

            if (result.kind == "sensor")
            {
                const SensorValue &reading = result.sensorValue;
                data["measurement_valid"] = result.available && reading.valid;
                data["measurement_status"] = result.available
                    ? measurementStatusName(reading.status) : "read_failed";
                if (result.available)
                {
                    JsonObject value = data["value"].to<JsonObject>();
                    value["numeric_value"] = reading.value.numericValue;
                    value["value_type"] = valueTypeName(reading.value.valueType);
                    data["unit"] = reading.unit;
                    data["timestamp"] = reading.timestamp;
                    JsonObject sample=data["sample"].to<JsonObject>();sample["id"]=result.sampleId;
                    sample["freshness_limit_ms"]=result.freshnessLimitMs;
                    if(result.sampleAgeKnown)sample["age_ms"]=result.sampleAgeMs;else sample["age_ms"]=nullptr;
                    if(result.rawSensorValue.valid){data["raw_value"]["numeric_value"]=result.rawSensorValue.value.numericValue;data["raw_value"]["value_type"]=valueTypeName(result.rawSensorValue.value.valueType);}
                }
            }
            else
            {
                if (result.available)
                {
                    JsonObject value = data["value"].to<JsonObject>();
                    value["numeric_value"] = result.actuatorValue.numericValue;
                    value["value_type"] = valueTypeName(result.actuatorValue.valueType);
                }
                else
                {
                    data["read_status"] = "read_failed";
                }
            }

            String output;
            serializeJson(response, output);
            return output;
        }

        bool parseCapabilityValueType(const String &name, ValueType &type)
        {
            if (name == "int32") type = ValueType::Int32;
            else if (name == "uint32") type = ValueType::UInt32;
            else if (name == "float32") type = ValueType::Float32;
            else if (name == "float64") type = ValueType::Float64;
            else return false;
            return true;
        }

        String makeInvokeActuatorResponse(const String &requestId, const JsonDocument &request)
        {
            JsonVariantConst cap = request["capability_id"];
            JsonVariantConst channel = request["channel_id"];
            if (!cap.is<const char *>() || !channel.is<const char *>())
                return makeErrorResponse(requestId, "INVALID_REQUEST", "capability_id and channel_id must be strings.");
            const String capId = cap.as<String>();
            const String channelId = channel.as<String>();
            if (capId.isEmpty() || channelId.isEmpty() || capId.length() > 64 || channelId.length() > 64)
                return makeErrorResponse(requestId, "INVALID_REQUEST", "Invalid capability or channel identifier.");
            if (!productCapabilityResolverReady())
                return makeErrorResponse(requestId, "CAPABILITY_RUNTIME_NOT_READY", "Capability resolver is not initialized.");
            const CapabilityChannelResolution resolved = productCapabilityResolver().resolve(capId.c_str(), channelId.c_str());
            if (resolved.kind != "actuator" || !resolved.isOperational() || !resolved.component)
                return makeErrorResponse(requestId, "ACTUATOR_NOT_OPERATIONAL", "Actuator channel is unavailable.");
            auto *driver = resolved.component->asActuatorDriver();
            if (!driver || resolved.declaredValueType!="trigger")
                return makeErrorResponse(requestId, "NOT_TRIGGERABLE", "Only procedure trigger channels may be invoked.");
            NumericValue state;
            if (!driver->get(state) || state.numericValue != "0")
                return makeErrorResponse(requestId, "ACTUATOR_BUSY", "Procedure actuator is not idle.");
            NumericValue command;
            command.valueType = ValueType::UInt32;
            command.numericValue = "1";
            if (!dispatchActuatorCommand(resolved, command))
                return makeErrorResponse(requestId, "ACTUATOR_REJECTED", "Procedure actuator rejected the invocation.");
            JsonDocument response{prakiva::psramJsonAllocator()};
            response["request_id"] = requestId;
            response["protocol_version"] = PROTOCOL_VERSION;
            response["status"] = "ok";
            JsonObject payload = response["data"].to<JsonObject>();
            payload["capability_id"] = capId;
            payload["channel_id"] = channelId;
            payload["accepted"] = true;
            String output;
            serializeJson(response, output);
            return output;
        }

        // Read-only runtime state, sourced directly from the procedure actuator driver.
        String makeActuatorExecutionStateResponse(const String &requestId, const JsonDocument &request)
        {
            JsonVariantConst cap = request["capability_id"];
            JsonVariantConst channel = request["channel_id"];
            if (!cap.is<const char *>() || !channel.is<const char *>())
                return makeErrorResponse(requestId, "INVALID_REQUEST", "capability_id and channel_id must be strings.");
            const String capId = cap.as<String>();
            const String channelId = channel.as<String>();
            if (capId.isEmpty() || channelId.isEmpty() || capId.length() > 64 || channelId.length() > 64)
                return makeErrorResponse(requestId, "INVALID_REQUEST", "Invalid capability or channel identifier.");
            if (!productCapabilityResolverReady())
                return makeErrorResponse(requestId, "CAPABILITY_RUNTIME_NOT_READY", "Capability resolver is not initialized.");
            const CapabilityChannelResolution resolved = productCapabilityResolver().resolve(capId.c_str(), channelId.c_str());
            if (resolved.kind != "actuator" || !resolved.isOperational() || !resolved.component)
                return makeErrorResponse(requestId, "ACTUATOR_NOT_OPERATIONAL", "Actuator channel is unavailable.");
            auto *driver = resolved.component->asActuatorDriver();
            if (!driver || resolved.declaredValueType!="trigger")
                return makeErrorResponse(requestId, "NOT_TRIGGERABLE", "Only procedure trigger channels have execution state.");
            NumericValue state;
            if (!driver->get(state) || (state.numericValue != "0" && state.numericValue != "1"))
                return makeErrorResponse(requestId, "ACTUATOR_STATE_UNAVAILABLE", "Procedure actuator execution state is unavailable.");
            JsonDocument response{prakiva::psramJsonAllocator()};
            response["request_id"] = requestId;
            response["protocol_version"] = PROTOCOL_VERSION;
            response["status"] = "ok";
            JsonObject data = response["data"].to<JsonObject>();
            data["capability_id"] = capId;
            data["channel_id"] = channelId;
            data["execution_state"] = state.numericValue == "1" ? "RUNNING" : "IDLE";
            String output;
            serializeJson(response, output);
            return output;
        }

        String makeSetCapabilityResponse(const String &requestId, const JsonDocument &request)
        {
            JsonVariantConst capabilityIdValue = request["capability_id"];
            JsonVariantConst channelIdValue = request["channel_id"];
            JsonVariantConst valueObject = request["value"];

            if (!capabilityIdValue.is<const char *>() ||
                !channelIdValue.is<const char *>() ||
                !valueObject.is<JsonObjectConst>())
                return makeErrorResponse(requestId, "INVALID_REQUEST",
                    "capability_id, channel_id, and value object are required.");

            const String capabilityId = capabilityIdValue.as<String>();
            const String channelId = channelIdValue.as<String>();
            if (capabilityId.isEmpty() || capabilityId.length() > 64 ||
                channelId.isEmpty() || channelId.length() > 64)
                return makeErrorResponse(requestId, "INVALID_REQUEST",
                    "capability_id and channel_id must contain 1 to 64 characters.");

            JsonVariantConst numericValue = valueObject["numeric_value"];
            JsonVariantConst valueTypeValue = valueObject["value_type"];
            if (!numericValue.is<const char *>() || !valueTypeValue.is<const char *>())
                return makeErrorResponse(requestId, "INVALID_REQUEST",
                    "value.numeric_value and value.value_type must be strings.");

            NumericValue value;
            value.numericValue = numericValue.as<String>();
            if (!parseCapabilityValueType(valueTypeValue.as<String>(), value.valueType))
                return makeErrorResponse(requestId, "INVALID_VALUE_TYPE",
                    "value.value_type must be int32, uint32, float32, or float64.");

            const CapabilityWriteResult result = writeCapabilityChannel(
                capabilityId.c_str(), channelId.c_str(), value);

            switch (result.status)
            {
            case CapabilityOperationStatus::ResolverNotReady:
                return makeErrorResponse(requestId, "CAPABILITY_RUNTIME_NOT_READY",
                    "The capability resolver is not initialized.");
            case CapabilityOperationStatus::NotFound:
                return makeErrorResponse(requestId, "CAPABILITY_NOT_FOUND",
                    "The requested capability channel is not declared.");
            case CapabilityOperationStatus::NotOperational:
                return makeErrorResponse(requestId, "CAPABILITY_NOT_OPERATIONAL",
                    "The requested capability channel is not operational.");
            case CapabilityOperationStatus::NotActuator:
                return makeErrorResponse(requestId, "CAPABILITY_NOT_ACTUATOR",
                    "Only actuator channels can be modified.");
            case CapabilityOperationStatus::InterfaceMismatch:
                return makeErrorResponse(requestId, "CAPABILITY_INTERFACE_MISMATCH",
                    "The component does not implement the required actuator interface.");
            case CapabilityOperationStatus::InvalidValue:
                return makeErrorResponse(requestId, "INVALID_CAPABILITY_VALUE",
                    "The supplied value is invalid for the declared channel type.");
            case CapabilityOperationStatus::OutOfRange:
                return makeErrorResponse(requestId, "CAPABILITY_VALUE_OUT_OF_RANGE",
                    "The supplied value is outside the channel's declared range.");
            case CapabilityOperationStatus::DriverRejected:
                return makeErrorResponse(requestId, "ACTUATOR_WRITE_FAILED",
                    "The actuator driver rejected the requested value.");
            case CapabilityOperationStatus::Ok:
                break;
            }

            JsonDocument response{prakiva::psramJsonAllocator()};
            response["request_id"] = requestId;
            response["protocol_version"] = PROTOCOL_VERSION;
            response["status"] = "ok";
            JsonObject data = response["data"].to<JsonObject>();
            data["capability_id"] = capabilityId;
            data["channel_id"] = channelId;
            data["kind"] = result.kind;
            data["write_applied"] = result.writeApplied;
            data["readback_available"] = result.readbackAvailable;

            JsonObject applied = data["applied_value"].to<JsonObject>();
            applied["numeric_value"] = result.appliedValue.numericValue;
            applied["value_type"] = valueTypeName(result.appliedValue.valueType);

            if (result.readbackAvailable)
            {
                JsonObject current = data["current_value"].to<JsonObject>();
                current["numeric_value"] = result.currentValue.numericValue;
                current["value_type"] = valueTypeName(result.currentValue.valueType);
            }

            String output;
            serializeJson(response, output);
            return output;
        }

        String makeSetConfigurationResponse(const String &requestId, JsonDocument &request)
        {
            JsonVariantConst tokenValue = request["session_token"];
            if (!tokenValue.is<const char *>())
                return makeErrorResponse(requestId, "INVALID_REQUEST", "session_token must be a string.");
            if (!isOwnerSessionValid(tokenValue.as<String>()))
                return makeErrorResponse(requestId, "UNAUTHENTICATED", "A valid owner session is required for this operation.");

            JsonVariantConst configuration = request["configuration"];
            if(!request["expected_revision"].is<uint32_t>())return makeErrorResponse(requestId,"REVISION_REQUIRED","Read the controller configuration revision before applying changes.");
            if(!configurationRevisionMatches(request["expected_revision"],configurationRevision()))return makeErrorResponse(requestId,"CONFIGURATION_CONFLICT","Configuration changed since it was read. Reconnect and review before applying.");
            if (!configuration.is<JsonObjectConst>())
                return makeErrorResponse(requestId, "INVALID_REQUEST", "configuration must be a JSON object.");

            // The request owns this tree. Upgrade its configuration in place: a deep
            // JsonDocument::set() recursively copies the entire nested editor document
            // and can exhaust the HTTP/loop task stack before an acknowledgement.
            logApplyMemory("before migration");
            String migrationError;
            if(!migrateSensorSources(request["configuration"].as<JsonObject>(),migrationError) || !migrateUserComponents(request["configuration"].as<JsonObject>(),migrationError) || !migrateEndpoints(request["configuration"].as<JsonObject>(),migrationError) || !migrateChannels(request["configuration"].as<JsonObject>(),migrationError) || request.overflowed())
                return makeErrorResponse(requestId,"SENSOR_SOURCE_MIGRATION_FAILED",migrationError.c_str());
            logApplyMemory("before validation");
            String validationMessage;
            String validationErrorCode;
            struct PreparedGuard { ~PreparedGuard(){discardPreparedProductConfiguration();} } preparedGuard;
            if (!prepareProductConfiguration(configuration.as<JsonObjectConst>(),
                    validationMessage, &validationErrorCode))
                return makeErrorResponse(requestId, validationErrorCode.c_str(),
                                         validationMessage.c_str());

            logApplyMemory("after validation");
            uint32_t configurationTimestamp = 0;
            if (!getCurrentUnixTime(configurationTimestamp))
                return makeErrorResponse(requestId, "TIME_INVALID", "The controller clock must be valid before saving configuration.");

            String errorCode, errorMessage;
            if (!saveConfiguration(configuration, configurationTimestamp, errorCode, errorMessage))
                return makeErrorResponse(requestId, errorCode.c_str(), errorMessage.c_str());

            logApplyMemory("after persistence");
            // Validation ran before persistence; activate sensor sources/functions
            // without scheduling a reboot or invalidating the owner session.
            if (!applyProductConfiguration(configuration.as<JsonObjectConst>(), validationMessage))
                return makeErrorResponse(requestId, "SENSOR_SOURCE_APPLY_FAILED",
                                         validationMessage.c_str());

            logApplyMemory("after live application");
            logApplyMemory("after scheduler reload");
            JsonDocument response{prakiva::psramJsonAllocator()};
            response["request_id"] = requestId;
            response["protocol_version"] = PROTOCOL_VERSION;
            response["status"] = "ok";
            JsonObject data = response["data"].to<JsonObject>();
            data["saved"] = true;
            data["configuration_revision"]=configurationRevision();
            data["active_configuration_revision"]=activeConfigurationRevision();
            data["activation_state"]=configurationActivationState();
            data["reboot_required"] = pendingConfigurationReboot();
            data["storage"] = "littlefs";
            data["path"] = "/configuration.json";
            data["configuration_timestamp"] = configurationTimestamp;
            String output;
            serializeJson(response, output);
            return output;
        }

        String makeGetConfigurationResponse(const String &requestId, const JsonDocument &request)
        {
            JsonVariantConst tokenValue = request["session_token"];
            if (!tokenValue.is<const char *>() || !isOwnerSessionValid(tokenValue.as<String>()))
                return makeErrorResponse(requestId, "UNAUTHENTICATED", "A valid owner session is required for this operation.");

            String configurationJson;
            uint32_t configurationTimestamp = 0;
            String errorCode, errorMessage;
            if (!loadConfigurationJson(configurationJson, configurationTimestamp, errorCode, errorMessage))
            {
                if (errorCode == "CONFIGURATION_NOT_FOUND")
                {
                    JsonDocument response{prakiva::psramJsonAllocator()};
                    response["request_id"] = requestId;
                    response["protocol_version"] = PROTOCOL_VERSION;
                    response["status"] = "ok";
                    JsonObject data = response["data"].to<JsonObject>();
                    data["storage"] = "littlefs";
                    data["configuration_exists"] = false;
                    data["configuration_revision"]=configurationRevision();
                    data["active_configuration_revision"]=activeConfigurationRevision();
                    data["configuration_timestamp"] = 0;
                    data["configuration"] = nullptr;
                    String output;
                    serializeJson(response, output);
                    return output;
                }
                return makeErrorResponse(requestId, errorCode.c_str(), errorMessage.c_str());
            }
            // Build only the shallow response envelope as a JsonDocument.
            // Append the already-serialized configuration as raw JSON rather
            // than copying its deeply nested tree into a second JsonDocument.
            JsonDocument response{prakiva::psramJsonAllocator()};
            response["request_id"] = requestId;
            response["protocol_version"] = PROTOCOL_VERSION;
            response["status"] = "ok";
            JsonObject data = response["data"].to<JsonObject>();
            data["storage"] = "littlefs";
            data["configuration_exists"] = true;
            data["configuration_revision"]=configurationRevision();
            data["active_configuration_revision"]=activeConfigurationRevision();
            data["activation_state"]=configurationActivationState();
            data["reboot_required"] = pendingConfigurationReboot();
            data["configuration_timestamp"] = configurationTimestamp;

            String output;
            output.reserve(measureJson(response) + configurationJson.length() + 32);
            serializeJson(response, output);

            // The serialized shallow envelope ends with two braces: data and root.
            if (output.length() < 2 || output[output.length() - 2] != '}' || output[output.length() - 1] != '}')
                return makeErrorResponse(requestId, "INTERNAL_ERROR", "The configuration response could not be assembled.");

            output.remove(output.length() - 2);
            output += ",\"configuration\":";
            output += configurationJson;
            output += "}}";
            return output;
        }

        String makeTimestampResponse(const String &requestId)
        {
            JsonDocument response{prakiva::psramJsonAllocator()};
            response["request_id"] = requestId;
            response["protocol_version"] = PROTOCOL_VERSION;
            response["status"] = "ok";
            JsonObject data = response["data"].to<JsonObject>();
            data["device_id"] = getDeviceId();
            addTimeStatusJson(data);
            String output;
            serializeJson(response, output);
            return output;
        }

        String makeSetupStatusResponse(const String &requestId)
        {
            JsonDocument response{prakiva::psramJsonAllocator()};
            response["request_id"] = requestId;
            response["protocol_version"] = PROTOCOL_VERSION;
            response["status"] = "ok";

            JsonObject data = response["data"].to<JsonObject>();
            data["device_id"] = getDeviceId();
            data["setup_state"] = getSetupStateName();
            data["setup_required"] = (getSetupState() == SetupState::Unclaimed);

            String output;
            serializeJson(response, output);
            return output;
        }

        String makeClaimResponse(const String &requestId, const JsonDocument &request)
        {
            JsonVariantConst userIdValue = request["user_id"];
            JsonVariantConst passwordValue = request["password"];
            JsonVariantConst resetPinValue = request["reset_pin"];
            if (!userIdValue.is<const char *>() || !passwordValue.is<const char *>() ||
                !resetPinValue.is<const char *>())
                return makeErrorResponse(requestId, "INVALID_REQUEST", "The user_id, password, and reset_pin fields must be strings.");

            const String userId = userIdValue.as<String>();
            const String password = passwordValue.as<String>();
            const String resetPin = resetPinValue.as<String>();
            const ClaimResult result = claimOwnerAccount(userId, password, resetPin);
            switch (result)
            {
            case ClaimResult::Success:
            {
                JsonDocument response{prakiva::psramJsonAllocator()};
                response["request_id"] = requestId;
                response["protocol_version"] = PROTOCOL_VERSION;
                response["status"] = "ok";
                JsonObject data = response["data"].to<JsonObject>();
                data["device_id"] = getDeviceId();
                data["setup_state"] = getSetupStateName();
                data["setup_required"] = false;
                data["owner_user_id"] = userId;
                String output;
                serializeJson(response, output);
                return output;
            }
            case ClaimResult::NotReady:
                return makeErrorResponse(requestId, "CONFIG_NOT_READY", "The configuration state is not initialized.");
            case ClaimResult::AlreadyClaimed:
                return makeErrorResponse(requestId, "ALREADY_CLAIMED", "This controller has already been claimed.");
            case ClaimResult::InvalidUserId:
                return makeErrorResponse(requestId, "INVALID_USER_ID", "User ID must be 3 to 32 characters using letters, numbers, dot, underscore, or hyphen.");
            case ClaimResult::InvalidPassword:
                return makeErrorResponse(requestId, "INVALID_PASSWORD", "Password must be between 8 and 64 characters.");
            case ClaimResult::InvalidResetPin:
                return makeErrorResponse(requestId, "INVALID_RESET_PIN", "Reset PIN must contain exactly 10 digits.");
            case ClaimResult::CryptoFailure:
                return makeErrorResponse(requestId, "CRYPTO_FAILURE", "The controller could not securely process the password.");
            case ClaimResult::StorageFailure:
                return makeErrorResponse(requestId, "STORAGE_FAILURE", "Owner credentials could not be saved. The controller remains unclaimed.");
            }
            return makeErrorResponse(requestId, "INTERNAL_ERROR", "The claim operation failed.");
        }

        String makeAuthenticationResult(const String &requestId,AsyncAuthenticationResult result,const String &ticket,const String &ownerId) {
            if(result==AsyncAuthenticationResult::Pending||result==AsyncAuthenticationResult::Success) {
                JsonDocument response{psramJsonAllocator()};response["request_id"]=requestId;response["protocol_version"]=PROTOCOL_VERSION;response["status"]="ok";
                JsonObject data=response["data"].to<JsonObject>();data["device_id"]=getDeviceId();
                if(result==AsyncAuthenticationResult::Pending){data["authentication_pending"]=true;data["authentication_id"]=ticket;data["poll_after_ms"]=250;}
                else {
                    const String token=createOwnerSession();
                    if(token.isEmpty())return makeErrorResponse(requestId,"SESSION_CREATION_FAILED","The controller could not create an owner session");
                    data["authenticated"]=true;data["owner_user_id"]=ownerId;data["session_token"]=token;
                }
                if(response.overflowed()){if(result==AsyncAuthenticationResult::Success)invalidateOwnerSession();return makeErrorResponse(requestId,"INTERNAL_ERROR","Authentication response allocation failed");}
                String output;serializeJson(response,output);return output;
            }
            switch(result) {
            case AsyncAuthenticationResult::NotReady:return makeErrorResponse(requestId,"CONFIG_NOT_READY","Configuration is not ready");
            case AsyncAuthenticationResult::NotClaimed:return makeErrorResponse(requestId,"NOT_CLAIMED","This controller has not been claimed");
            case AsyncAuthenticationResult::InvalidCredentials:return makeErrorResponse(requestId,"INVALID_CREDENTIALS","The owner user ID or password is incorrect");
            case AsyncAuthenticationResult::CryptoFailure:return makeErrorResponse(requestId,"CRYPTO_FAILURE","The controller could not verify the password securely");
            case AsyncAuthenticationResult::StorageFailure:return makeErrorResponse(requestId,"STORAGE_FAILURE","Stored owner credentials could not be read");
            case AsyncAuthenticationResult::Busy:return makeErrorResponse(requestId,"AUTHENTICATION_BUSY","Another sign-in is pending; wait and try again");
            case AsyncAuthenticationResult::Expired:return makeErrorResponse(requestId,"AUTHENTICATION_EXPIRED","The sign-in request expired or was invalidated; sign in again");
            case AsyncAuthenticationResult::NoMemory:return makeErrorResponse(requestId,"AUTHENTICATION_NO_MEMORY","Insufficient memory for secure sign-in");
            default:return makeErrorResponse(requestId,"INTERNAL_ERROR","Authentication failed");
            }
        }
        String makeAuthenticateResponse(const String &requestId,const JsonDocument &request) {
            JsonVariantConst user=request["user_id"],password=request["password"];
            if(!user.is<const char*>()||!password.is<const char*>()||user.as<JsonString>().size()!=strlen(user.as<const char*>())||password.as<JsonString>().size()!=strlen(password.as<const char*>()))return makeErrorResponse(requestId,"INVALID_REQUEST","user_id and password must be strings without embedded NULs");
            String ticket;const auto result=beginOwnerAuthentication(user.as<String>(),password.as<String>(),ticket);
            return makeAuthenticationResult(requestId,result,ticket,String());
        }
        String makePollAuthenticationResponse(const String &requestId,const JsonDocument &request) {
            JsonVariantConst value=request["authentication_id"];
            if(!value.is<const char*>()||value.as<JsonString>().size()!=32)return makeErrorResponse(requestId,"INVALID_REQUEST","authentication_id must be 32 lowercase hexadecimal characters");
            const char *id=value.as<const char*>();for(size_t i=0;i<32;++i)if(!((id[i]>='0'&&id[i]<='9')||(id[i]>='a'&&id[i]<='f')))return makeErrorResponse(requestId,"INVALID_REQUEST","Invalid authentication_id");
            String owner;const String ticket=value.as<String>();const auto result=pollOwnerAuthentication(ticket,owner);
            return makeAuthenticationResult(requestId,result,ticket,owner);
        }

        String makeChangeOwnerPasswordResponse(const String &requestId, const JsonDocument &request)
        {
            if (!request["session_token"].is<const char *>() ||
                !request["current_password"].is<const char *>() ||
                !request["new_password"].is<const char *>())
                return makeErrorResponse(requestId, "INVALID_REQUEST", "session_token, current_password and new_password must be strings.");
            const auto result = changeOwnerPassword(request["session_token"].as<String>(),
                                                   request["current_password"].as<String>(),
                                                   request["new_password"].as<String>());
            switch (result)
            {
            case PasswordChangeResult::Success:
            {
                JsonDocument response{prakiva::psramJsonAllocator()};
                response["request_id"] = requestId;
                response["protocol_version"] = PROTOCOL_VERSION;
                response["status"] = "ok";
                JsonObject data = response["data"].to<JsonObject>();
                data["device_id"] = getDeviceId();
                data["password_changed"] = true;
                data["session_valid"] = false;
                String output;
                serializeJson(response, output);
                return output;
            }
            case PasswordChangeResult::NotReady:
                return makeErrorResponse(requestId, "CONFIG_NOT_READY", "The configuration state is not initialized.");
            case PasswordChangeResult::Unauthenticated:
                return makeErrorResponse(requestId, "UNAUTHENTICATED", "A valid owner session is required for this operation.");
            case PasswordChangeResult::InvalidCurrentPassword:
                return makeErrorResponse(requestId, "INVALID_CURRENT_PASSWORD", "The current password is incorrect.");
            case PasswordChangeResult::InvalidNewPassword:
                return makeErrorResponse(requestId, "INVALID_NEW_PASSWORD", "The new password must contain 8 to 64 bytes and differ from the current password.");
            case PasswordChangeResult::CryptoFailure:
                return makeErrorResponse(requestId, "CRYPTO_FAILURE", "The controller could not derive the password securely.");
            case PasswordChangeResult::StorageFailure:
                return makeErrorResponse(requestId, "STORAGE_FAILURE", "The credential operation could not be verified. Authenticate again before retrying.");
            }
            return makeErrorResponse(requestId, "INTERNAL_ERROR", "Password change failed.");
        }

        String makeValidateSessionResponse(const String &requestId, const JsonDocument &request)
        {
            JsonVariantConst tokenValue = request["session_token"];
            if (!tokenValue.is<const char *>())
                return makeErrorResponse(requestId, "INVALID_REQUEST", "The session_token field must be a string.");

            JsonDocument response{prakiva::psramJsonAllocator()};
            response["request_id"] = requestId;
            response["protocol_version"] = PROTOCOL_VERSION;
            response["status"] = "ok";
            JsonObject data = response["data"].to<JsonObject>();
            data["device_id"] = getDeviceId();
            data["session_valid"] = isOwnerSessionValid(tokenValue.as<String>());
            data["recovery_active"] = recoveryActive();
            String output;
            serializeJson(response, output);
            return output;
        }

        String makeLogoutResponse(const String &requestId, const JsonDocument &request)
        {
            JsonVariantConst tokenValue = request["session_token"];
            if (!tokenValue.is<const char *>())
                return makeErrorResponse(requestId, "INVALID_REQUEST", "The session_token field must be a string.");

            const bool loggedOut = revokeOwnerSession(tokenValue.as<String>());
            JsonDocument response{prakiva::psramJsonAllocator()};
            response["request_id"] = requestId;
            response["protocol_version"] = PROTOCOL_VERSION;
            response["status"] = "ok";
            JsonObject data = response["data"].to<JsonObject>();
            data["device_id"] = getDeviceId();
            data["logged_out"] = loggedOut;
            String output;
            serializeJson(response, output);
            return output;
        }

        String makeHelloWorldResponse(const String &requestId, const JsonDocument &request)
        {
            JsonVariantConst tokenValue = request["session_token"];
            if (!tokenValue.is<const char *>())
                return makeErrorResponse(requestId, "INVALID_REQUEST", "The session_token field must be a string.");

            if (!isOwnerSessionValid(tokenValue.as<String>()))
                return makeErrorResponse(requestId, "UNAUTHENTICATED", "A valid owner session is required for this operation.");

            JsonDocument response{prakiva::psramJsonAllocator()};
            response["request_id"] = requestId;
            response["protocol_version"] = PROTOCOL_VERSION;
            response["status"] = "ok";
            JsonObject data = response["data"].to<JsonObject>();
            data["device_id"] = getDeviceId();
            data["message"] = "Hello, world!";
            String output;
            serializeJson(response, output);
            return output;
        }

        String makeWifiStatusResponse(const String &requestId)
        {
            JsonDocument response{prakiva::psramJsonAllocator()};
            response["request_id"] = requestId;
            response["protocol_version"] = PROTOCOL_VERSION;
            response["status"] = "ok";
            JsonObject data = response["data"].to<JsonObject>();
            data["wifi_type"] = prakiva::wifiModeName();
            data["wifi_status"] = prakiva::wifiStatusName();
            if (WiFi.status() == WL_CONNECTED && strcmp(prakiva::wifiModeName(), "STA") == 0)
                data["ssid"] = WiFi.SSID();
            String output;
            serializeJson(response, output);
            return output;
        }

        String makeSetWifiResponse(const String &requestId, const JsonDocument &request)
        {
            JsonVariantConst tokenValue = request["session_token"];
            JsonVariantConst typeValue = request["wifi_type"];
            JsonVariantConst ssidValue = request["ssid"];
            JsonVariantConst passwordValue = request["password"];
            if (!tokenValue.is<const char *>() || !typeValue.is<const char *>() ||
                !ssidValue.is<const char *>() || !passwordValue.is<const char *>())
                return makeErrorResponse(requestId, "INVALID_REQUEST", "session_token, wifi_type, ssid, and password must be strings.");
            if (!isOwnerSessionValid(tokenValue.as<String>()))
                return makeErrorResponse(requestId, "UNAUTHENTICATED", "A valid owner session is required for this operation.");
            String errorCode, errorMessage;
            if (!configureWifi(typeValue.as<String>(), ssidValue.as<String>(), passwordValue.as<String>(), errorCode, errorMessage))
                return makeErrorResponse(requestId, errorCode.c_str(), errorMessage.c_str());
            JsonDocument response{prakiva::psramJsonAllocator()};
            response["request_id"] = requestId;
            response["protocol_version"] = PROTOCOL_VERSION;
            response["status"] = "ok";
            JsonObject data = response["data"].to<JsonObject>();
            data["wifi_type"] = typeValue.as<String>();
            data["wifi_status"] = "switching_network";
            data["reconnect_required"] = true;
            String output;
            serializeJson(response, output);
            return output;
        }

        String makeResetResponse(const String &requestId, const JsonDocument &request)
        {
            JsonVariantConst pinValue = request["pin"];
            if (!pinValue.is<const char *>())
                return makeErrorResponse(requestId, "INVALID_REQUEST", "The pin field must be a string.");

            const ResetResult result = resetController(pinValue.as<String>());
            switch (result)
            {
            case ResetResult::Success:
            {
                resetWifiToFactory();
                JsonDocument response{prakiva::psramJsonAllocator()};
                response["request_id"] = requestId;
                response["protocol_version"] = PROTOCOL_VERSION;
                response["status"] = "ok";
                JsonObject data = response["data"].to<JsonObject>();
                data["device_id"] = getDeviceId();
                data["setup_state"] = getSetupStateName();
                data["setup_required"] = true;
                String output;
                serializeJson(response, output);
                return output;
            }
            case ResetResult::NotReady:
                return makeErrorResponse(requestId, "CONFIG_NOT_READY", "The configuration state is not initialized.");
            case ResetResult::InvalidPin:
                return makeErrorResponse(requestId, "INVALID_RESET_PIN", "The reset PIN is invalid.");
            case ResetResult::StorageFailure:
                return makeErrorResponse(requestId, "STORAGE_FAILURE", "Controller reset could not be completed and verified.");
            }
            return makeErrorResponse(requestId, "INTERNAL_ERROR", "The reset operation failed.");
        }

        bool requireOwnerSession(const String &requestId, const JsonDocument &request, String &errorResponse)
        {
            JsonVariantConst tokenValue = request["session_token"];
            if (!tokenValue.is<const char *>() || !isOwnerSessionValid(tokenValue.as<String>()))
            {
                errorResponse = makeErrorResponse(requestId, "UNAUTHENTICATED", "A valid owner session is required for this operation.");
                return false;
            }
            return true;
        }

        String makeTimeStatusResponse(const String &requestId)
        {
            JsonDocument response{prakiva::psramJsonAllocator()};
            response["request_id"] = requestId;
            response["protocol_version"] = PROTOCOL_VERSION;
            response["status"] = "ok";
            JsonObject data = response["data"].to<JsonObject>();
            data["device_id"] = getDeviceId();
            addTimeStatusJson(data);
            String output;
            serializeJson(response, output);
            return output;
        }

        String makeTimeSyncResponse(const String &requestId, const JsonDocument &request, bool fromNtp)
        {
            String authError;
            if (!requireOwnerSession(requestId, request, authError))
                return authError;

            String errorCode, errorMessage;
            bool ok = false;
            if (fromNtp)
            {
                ok = syncTimeFromNtp(errorCode, errorMessage);
            }
            else
            {
                JsonVariantConst timestampValue = request["unix_time"];
                if (!timestampValue.is<uint32_t>())
                    return makeErrorResponse(requestId, "INVALID_REQUEST", "unix_time must be a Unix timestamp in seconds (integer). ");
                ok = syncTimeFromPhone(timestampValue.as<uint32_t>(), errorCode, errorMessage);
            }

            if (!ok)
                return makeErrorResponse(requestId, errorCode.c_str(), errorMessage.c_str());

            JsonDocument response{prakiva::psramJsonAllocator()};
            response["request_id"] = requestId;
            response["protocol_version"] = PROTOCOL_VERSION;
            response["status"] = "ok";
            JsonObject data = response["data"].to<JsonObject>();
            data["device_id"] = getDeviceId();
            data["sync_source"] = fromNtp ? "ntp" : "phone";
            addTimeStatusJson(data);
            String output;
            serializeJson(response, output);
            return output;
        }

        String makeSetScheduleOffsetResponse(const String &requestId, const JsonDocument &request)
        {
            String authError;
            if (!requireOwnerSession(requestId, request, authError))
                return authError;

            JsonVariantConst offsetValue = request["offset_minutes"];
            if (!offsetValue.is<int>())
                return makeErrorResponse(requestId, "INVALID_REQUEST", "offset_minutes must be an integer between -720 and 720.");

            String errorCode, errorMessage;
            if (!setScheduleOffsetMinutes(static_cast<int16_t>(offsetValue.as<int>()), errorCode, errorMessage))
                return makeErrorResponse(requestId, errorCode.c_str(), errorMessage.c_str());

            JsonDocument response{prakiva::psramJsonAllocator()};
            response["request_id"] = requestId;
            response["protocol_version"] = PROTOCOL_VERSION;
            response["status"] = "ok";
            JsonObject data = response["data"].to<JsonObject>();
            data["device_id"] = getDeviceId();
            addTimeStatusJson(data);
            String output;
            serializeJson(response, output);
            return output;
        }

    } // namespace

    String handleProtocolRequest(const String &requestJson)
    {
        if (requestJson.length() > MAX_REQUEST_BYTES)
        {
            return makeErrorResponse(
                "",
                "REQUEST_TOO_LARGE",
                "The request exceeds the maximum permitted size.");
        }

        JsonDocument request{prakiva::psramJsonAllocator()};
        const DeserializationError parseError = deserializeJson(
            request,
            requestJson,
            DeserializationOption::NestingLimit(JSON_NESTING_LIMIT));

        if (parseError)
        {
            PRAKIVA_LOGE("API", "JSON parse failed: %s; body length: %u bytes",
                parseError.c_str(),
                static_cast<unsigned>(requestJson.length()));

            return makeErrorResponse(
                "",
                "INVALID_JSON",
                "The request is not valid JSON.");
        }

        if (!request.is<JsonObject>())
        {
            return makeErrorResponse(
                "",
                "INVALID_REQUEST",
                "The request must be a JSON object.");
        }

        JsonVariantConst requestIdValue = request["request_id"];
        JsonVariantConst operationValue = request["operation"];
        JsonVariantConst versionValue = request["protocol_version"];

        if (!requestIdValue.is<const char *>() ||
            !operationValue.is<const char *>() ||
            !versionValue.is<const char *>())
        {
            return makeErrorResponse(
                "",
                "INVALID_REQUEST",
                "Required fields must be strings.");
        }

        const String requestId = requestIdValue.as<String>();
        const String operation = operationValue.as<String>();
        recordApiOperation(operation.c_str());
        const String version = versionValue.as<String>();

        if (requestId.isEmpty() || requestId.length() > 64)
        {
            return makeErrorResponse(
                "",
                "INVALID_REQUEST",
                "The request ID must contain 1 to 64 characters.");
        }

        if (version != PROTOCOL_VERSION)
        {
            return makeErrorResponse(
                requestId,
                "UNSUPPORTED_VERSION",
                "The requested protocol version is not supported.");
        }

        if(!recoveryOperationAllowed(operation)){
            String authError;if(!requireOwnerSession(requestId,request,authError))return authError;
            return makeErrorResponse(requestId,"CONTROLLER_RECOVERY_REQUIRED","Automation is stopped. Open controller recovery to inspect and repair the configuration.");
        }
        if(operation=="get_recovery_status"||operation=="export_recovery_configuration"||operation=="repair_configuration"){
            String authError;if(!requireOwnerSession(requestId,request,authError))return authError;
            JsonDocument response{psramJsonAllocator()};response["request_id"]=requestId;response["protocol_version"]=PROTOCOL_VERSION;response["status"]="ok";
            JsonObject data=response["data"].to<JsonObject>();
            if(operation=="export_recovery_configuration"){
                if(!request["location"].is<const char*>()||(request["location"]!="active"&&request["location"]!="archive"))return makeErrorResponse(requestId,"INVALID_REQUEST","Choose active or archive configuration");
                String raw,error;if(!exportRecoveryConfiguration(request["location"]=="archive",raw,error))return makeErrorResponse(requestId,"RECOVERY_EXPORT_FAILED",error.c_str());
                data["device_id"]=getDeviceId();data["location"].set(request["location"]);data["raw_record"]=raw;data["bytes"]=raw.length();
            }else{
                if(operation=="repair_configuration"){
                    if(!recoveryActive())return makeErrorResponse(requestId,"RECOVERY_NOT_ACTIVE","Repair is available only while automation is stopped in Recovery Mode");
                    if(otaInterlockPhase()!=OtaInterlockPhase::Normal||controllerRebootPending())return makeErrorResponse(requestId,"CONTROLLER_BUSY","Wait for the current administrative operation");
                    if(!request["expected_revision"].is<uint32_t>()||request["expected_revision"].as<uint32_t>()!=configurationRevision())return makeErrorResponse(requestId,"CONFIGURATION_CONFLICT","Refresh recovery status before repairing");
                    if(!request["confirmation"].is<const char*>()||request["confirmation"]!="REPAIR USER CONFIGURATION")return makeErrorResponse(requestId,"CONFIRMATION_REQUIRED","Explicit repair confirmation required");
                    String error;bool ok=false;
                    if(request["action"]=="clear_user_configuration")ok=clearUserConfigurationForRecovery(error);
                    else if(request["action"]=="bypass_once")ok=bypassUserConfigurationOnce(error);
                    else return makeErrorResponse(requestId,"INVALID_REQUEST","Choose clear_user_configuration or bypass_once");
                    if(!ok)return makeErrorResponse(requestId,"RECOVERY_REPAIR_FAILED",error.c_str());
                    data["reboot_required"]=true;data["automation_stopped"]=true;
                }
                appendRecoveryStatus(data);
            }
            if(response.overflowed())return makeErrorResponse(requestId,"OUT_OF_MEMORY","Recovery response allocation failed");
            String output;const size_t bytes=measureJson(response);if(!output.reserve(bytes+1)||serializeJson(response,output)!=bytes)return makeErrorResponse(requestId,"OUT_OF_MEMORY","Recovery response could not be serialized completely");return output;
        }
        if(endpointTransportForOperation(operation.c_str())){
            String authError;if(!requireOwnerSession(requestId,request,authError))return authError;
            JsonDocument response{psramJsonAllocator()};response["request_id"]=requestId;response["protocol_version"]=PROTOCOL_VERSION;response["status"]="ok";
            if(const char *error=endpointTransportOperation(operation,request.as<JsonObjectConst>(),response["data"].to<JsonObject>()))return makeErrorResponse(requestId,error,"Transport operation could not complete.");
            if(response.overflowed())return makeErrorResponse(requestId,"OUT_OF_MEMORY","Transport response allocation failed");
            String output;serializeJson(response,output);return output;
        }
        if(operation=="enter_debug"||operation=="exit_debug"||operation=="get_debug"||operation=="debug_heartbeat"||operation=="debug_acquire"||operation=="debug_override"||operation=="debug_reset"||operation=="debug_evaluate"||operation=="debug_fetch"){
            String authError;if(!requireOwnerSession(requestId,request,authError))return authError;
            JsonDocument response{psramJsonAllocator()};response["request_id"]=requestId;response["protocol_version"]=PROTOCOL_VERSION;response["status"]="ok";
            if(const char *error=debugOperation(operation,request.as<JsonObjectConst>(),response["data"].to<JsonObject>()))return makeErrorResponse(requestId,error,"Debug operation could not complete. Inspect controller state and retry.");
            if(response.overflowed())return makeErrorResponse(requestId,"OUT_OF_MEMORY","Debug response allocation failed");
            String output;serializeJson(response,output);return output;
        }
        if(debugActive()&&(operation=="set_configuration"||operation=="set_capability"||operation=="invoke_actuator"||operation=="invoke_resource"||operation=="start_procedure"||operation=="begin_ota"||operation=="set_sensor_calibration"||operation=="clear_sensor_calibration"||operation=="set_wifi_config"||operation=="set_system_timing"||operation=="sync_time_phone"||operation=="sync_time_ntp"||operation=="set_schedule_offset"||operation=="factory_reset_controller"||operation=="reset_controller")){
            String authError;if(!requireOwnerSession(requestId,request,authError))return authError;
            return makeErrorResponse(requestId,"DEBUG_ACTIVE","Exit debug mode before changing controller configuration or dispatching commands.");
        }
        // Central OTA admission control. Keep autonomous execution independent.
        // Recovery/claim and slave operations have their own credential models;
        // reject them without invoking their handlers while interlocked.
        const auto otaPhase = otaInterlockPhase();
        if (otaPhase != OtaInterlockPhase::Normal)
        {
            const bool ownerAdministrative =
                operation == "set_configuration" ||
                operation == "set_sensor_calibration" || operation == "clear_sensor_calibration" ||
                operation == "set_wifi_config" || operation == "change_owner_password" ||
                operation == "set_system_timing" || operation == "set_network_monitor" ||
                operation == "sync_time_phone" || operation == "sync_time_ntp" ||
                operation == "set_schedule_offset" || operation == "acknowledge_alerts" ||
                operation == "reboot_controller" || operation == "factory_reset_controller";
            const bool recoveryAdministrative = operation == "claim_controller" || operation == "reset_controller";
            const bool blockExternalActuation = otaPhase == OtaInterlockPhase::ActivationOrTrial;
            const bool ownerActuation = blockExternalActuation &&
                (operation == "set_capability" || operation == "invoke_actuator" || operation == "invoke_resource");
            const bool slaveActuation = blockExternalActuation && operation == "set_slave_actuator";
            if (ownerAdministrative || ownerActuation)
            {
                String authError;
                if (!requireOwnerSession(requestId, request, authError)) return authError;
            }
            if (ownerAdministrative || recoveryAdministrative || ownerActuation || slaveActuation)
                return makeErrorResponse(requestId, "OTA_BUSY", "Operation unavailable during an active OTA transaction or trial boot.");
        }

        if (operation == "get_system_timing" || operation == "set_system_timing")
        {
            String authError;
            if (!requireOwnerSession(requestId, request, authError)) return authError;
            if (operation == "set_system_timing") {
                if (!request["controller_cycle_seconds"].is<uint32_t>())
                    return makeErrorResponse(requestId, "INVALID_REQUEST", "controller_cycle_seconds is required.");
                if(request["controller_cycle_seconds"].as<uint32_t>()<MIN_CONTROLLER_CYCLE_SECONDS||request["controller_cycle_seconds"].as<uint32_t>()>MAX_CONTROLLER_CYCLE_SECONDS)
                    return makeErrorResponse(requestId,"INVALID_REQUEST","Controller cycle must be between 1 and 60 seconds.");
                String error;
                if(!request["remote_sensor_interval_seconds"].isUnbound()||!request["remote_actuator_interval_seconds"].isUnbound())return makeErrorResponse(requestId,"TIMING_CONTRACT_CHANGED","Use OUT and IN endpoint flood-control settings.");
                const bool hasOut = !request["out_endpoint_flood_control_seconds"].isUnbound();
                const bool hasIn = !request["in_endpoint_flood_control_seconds"].isUnbound();
                if (hasOut != hasIn || (hasOut && (!request["out_endpoint_flood_control_seconds"].is<uint32_t>() || !request["in_endpoint_flood_control_seconds"].is<uint32_t>())))
                    return makeErrorResponse(requestId,"INVALID_REQUEST","Supply both endpoint flood controls as integer seconds.");
                if (hasOut && !setEndpointFloodControls(request["out_endpoint_flood_control_seconds"].as<uint32_t>(), request["in_endpoint_flood_control_seconds"].as<uint32_t>(), error))
                    return makeErrorResponse(requestId,"INVALID_REQUEST",error.c_str());
                if (!setControllerCycleSeconds(request["controller_cycle_seconds"].as<uint32_t>(), error))
                    return makeErrorResponse(requestId, "INVALID_REQUEST", error.c_str());
            }
            JsonDocument response{prakiva::psramJsonAllocator()};
            response["request_id"] = requestId;
            response["protocol_version"] = PROTOCOL_VERSION;
            response["status"] = "ok";
            JsonObject data = response["data"].to<JsonObject>();
            addControllerCycleStatus(data);
            String output; serializeJson(response, output); return output;
        }

        if (operation == "get_network_monitor" || operation == "set_network_monitor")
        {
            String authError;
            if (!requireOwnerSession(requestId, request, authError)) return authError;
            if (operation == "set_network_monitor") {
                if (!request["enabled"].is<bool>() || !request["target_mode"].is<const char *>() ||
                    !request["interval_cycles"].is<uint32_t>())
                    return makeErrorResponse(requestId, "INVALID_REQUEST", "enabled, target_mode and interval_cycles are required.");
                const String mode = request["target_mode"].as<String>();
                if (mode != "gateway" && mode != "custom")
                    return makeErrorResponse(requestId, "INVALID_REQUEST", "target_mode must be gateway or custom.");
                const String address = request["monitor_address"] | "";
                String error;
                if (!configureNetworkMonitor(request["enabled"].as<bool>(), mode == "gateway", address,
                                             request["interval_cycles"].as<uint32_t>(), error))
                    return makeErrorResponse(requestId, "INVALID_REQUEST", error.c_str());
            }
            JsonDocument response{prakiva::psramJsonAllocator()};
            response["request_id"] = requestId;
            response["protocol_version"] = PROTOCOL_VERSION;
            response["status"] = "ok";
            JsonObject data = response["data"].to<JsonObject>();
            addNetworkMonitorStatus(data);
            String output; serializeJson(response, output); return output;
        }

        if (operation == "get_last_boot_log")
        {
            String authError;
            if (!requireOwnerSession(requestId, request, authError)) return authError;
            JsonDocument response{prakiva::psramJsonAllocator()};
            response["request_id"] = requestId;
            response["protocol_version"] = PROTOCOL_VERSION;
            response["status"] = "ok";
            JsonObject data = response["data"].to<JsonObject>();
            addLastBootLog(data);
            String output; serializeJson(response, output); return output;
        }

        if (operation == "get_alerts" || operation == "acknowledge_alerts")
        {
            String authError;
            if (!requireOwnerSession(requestId, request, authError)) return authError;
            uint32_t removed = 0;
            if (operation == "acknowledge_alerts") {
                JsonVariantConst v = request["through_id"];
                if (!v.is<uint32_t>() || v.as<uint32_t>() == 0)
                    return makeErrorResponse(requestId, "INVALID_REQUEST", "through_id must be a positive integer.");
                if (!acknowledgeAlerts(v.as<uint32_t>(), removed))
                    return makeErrorResponse(requestId, "ALERT_STORAGE_ERROR", "Unable to acknowledge alerts or invalid through_id.");
            }
            JsonDocument response{prakiva::psramJsonAllocator()};
            response["request_id"] = requestId;
            response["protocol_version"] = PROTOCOL_VERSION;
            response["status"] = "ok";
            JsonObject data = response["data"].to<JsonObject>();
            if (operation == "acknowledge_alerts") data["removed"] = removed;
            addQueuedAlerts(data);
            String output; serializeJson(response, output); return output;
        }

        if (operation == "set_slave_actuator")
            return makeErrorResponse(requestId, "OPERATION_RETIRED", "Use the authenticated incoming endpoint path; actuator policies consume its cache.");

        if (operation == "get_actuator_execution_state")
        {
            String authError;
            if (!requireOwnerSession(requestId, request, authError))
                return authError;
            return makeActuatorExecutionStateResponse(requestId, request);
        }

        if (operation == "invoke_actuator")
        {
            String authError;
            if (!requireOwnerSession(requestId, request, authError))
                return authError;
            return makeInvokeActuatorResponse(requestId, request);
        }

        if (operation == "get_ota_status" || operation == "begin_ota" || operation == "finish_ota" || operation == "abort_ota" || operation == "commit_ota")
        {
            String authError;
            if (!requireOwnerSession(requestId, request, authError))
                return authError;
            JsonDocument response{prakiva::psramJsonAllocator()};
            response["request_id"] = requestId;
            response["protocol_version"] = PROTOCOL_VERSION;
            response["status"] = "ok";
            const String token = request["session_token"].as<String>();
            const char *error = nullptr;
            if (operation == "begin_ota") {
                if (!request["manifest"].is<const char *>() || !request["signature_hex"].is<const char *>())
                    return makeErrorResponse(requestId, "INVALID_REQUEST", "manifest and signature_hex required.");
                error = beginOta(token, request["manifest"].as<String>(), request["signature_hex"].as<String>());
            } else if (operation == "finish_ota") error = finishOta(token);
            else if (operation == "abort_ota") error = abortOta(token);
            else if (operation == "commit_ota") {
                if (resourceManager.outBusy()) return makeErrorResponse(requestId, "RESOURCE_BUSY", "Wait for outstanding OUT commands before OTA activation.");
                error = commitOta(token);
            }
            if (error) return makeErrorResponse(requestId, error, "OTA staging operation failed.");
            appendOtaStatus(response["data"].to<JsonObject>());
            String output;
            serializeJson(response, output);
            return output;
        }

        if (operation == "get_capabilities")
        {
            // Capability details are part of the authenticated controller state.
            // Unauthenticated setup uses get_device_info/get_setup_status and UDP discovery.
            String authError;
            if (!requireOwnerSession(requestId, request, authError))
                return authError;
            return makeCapabilitiesResponse(requestId);
        }

        if (operation == "invoke_resource")
        {
            String authError;
            if (!requireOwnerSession(requestId, request, authError)) return authError;
            const char *id = request["resource_id"] | "";
            if (!id[0]) return makeErrorResponse(requestId, "INVALID_REQUEST", "resource_id is required.");
            uint32_t sequence = 0;
            const char *error = resourceManager.submitCommand(id, request["value"], sequence, request["arguments"]);
            if (error) return makeErrorResponse(requestId, error, "Resource command not accepted.");
            JsonDocument response{prakiva::psramJsonAllocator()};
            response["request_id"] = requestId;
            response["protocol_version"] = PROTOCOL_VERSION;
            response["status"] = "ok";
            response["data"]["command_sequence"] = sequence;
            response["data"]["accepted"] = true;
            String output; serializeJson(response, output); return output;
        }

        if (operation == "prepare_configuration") {
            PRAKIVA_LOGD("CONFIG", "received request (%u bytes)",static_cast<unsigned>(requestJson.length()));
            String authError;
            if(!requireOwnerSession(requestId,request,authError))return authError;
            if(!request["configuration"].is<JsonObjectConst>())return makeErrorResponse(requestId,"INVALID_REQUEST","configuration must be an object");
            JsonObject candidate=request["configuration"].as<JsonObject>();
            String error,code;
            const char *stage="sensor source normalization";
            bool valid=migrateSensorSources(candidate,error);
            if(valid){stage="component normalization";valid=migrateUserComponents(candidate,error);}
            if(valid){stage="endpoint normalization";valid=migrateEndpoints(candidate,error);}
            if(valid){stage="channel normalization";valid=migrateChannels(candidate,error);}
            if(valid&&request.overflowed()){valid=false;code="CONFIGURATION_ALLOCATION_FAILED";error="Configuration normalization ran out of memory";}
            if(valid){stage="runtime preparation";valid=prepareProductConfiguration(candidate,error,&code);}
            if(!valid) {
                if(code.isEmpty())code="INVALID_CONFIGURATION";
                if(error.isEmpty())error="Configuration preparation failed without a detailed reason";
                // Report the validation stage, never the configuration or its secrets.
                PRAKIVA_LOGW("CONFIG", "%s: %s: %s",stage,code.c_str(),error.c_str());
                return makeErrorResponse(requestId,code.c_str(),error.c_str());
            }
            discardPreparedProductConfiguration();
            PRAKIVA_LOGD("CONFIG", "validation passed (%u configuration bytes)",static_cast<unsigned>(measureJson(candidate)));
            JsonDocument response{prakiva::psramJsonAllocator()};
            response["request_id"]=requestId;response["protocol_version"]=PROTOCOL_VERSION;response["status"]="ok";
            response["data"]["base_revision"]=configurationRevision();
            response["data"]["reboot_required"]=configurationRequiresReboot(candidate);
            response["data"]["configuration_bytes"]=measureJson(candidate);
            response["data"]["max_record_bytes"]=MAX_CONFIGURATION_RECORD_BYTES;
            if(response.overflowed())return makeErrorResponse(requestId,"INTERNAL_ERROR","Configuration preparation allocation failed");
            String output;
            if(!serializeConfigurationResponse(response.as<JsonObjectConst>(),candidate,output))
                return makeErrorResponse(requestId,"INTERNAL_ERROR","Prepared configuration response allocation failed");
            return output;
        }
        if (operation == "get_functions") {
            String authError;
            if (!requireOwnerSession(requestId,request,authError)) return authError;
            JsonDocument response{prakiva::psramJsonAllocator()};
            response["request_id"]=requestId;response["protocol_version"]=PROTOCOL_VERSION;response["status"]="ok";
            appendFunctionStatus(response["data"].to<JsonObject>());
            if(response.overflowed()) return makeErrorResponse(requestId,"INTERNAL_ERROR","Function status allocation failed");
            String output;serializeJson(response,output);return output;
        }
        if (operation == "get_system_diagnostics") {
            String authError;
            if (!requireOwnerSession(requestId, request, authError)) return authError;
            JsonDocument response{prakiva::psramJsonAllocator()};
            response["request_id"] = requestId;
            response["protocol_version"] = PROTOCOL_VERSION;
            response["status"] = "ok";
            appendSystemDiagnostics(response["data"].to<JsonObject>());
            if (response.overflowed()) return makeErrorResponse(requestId, "INTERNAL_ERROR", "Diagnostic allocation failed.");
            String output; serializeJson(response, output); return output;
        }
        if(operation=="get_events") {
            String authError;if(!requireOwnerSession(requestId,request,authError))return authError;
            JsonDocument response{psramJsonAllocator()},events{psramJsonAllocator()};
            if(!copyEventImage(events))return makeErrorResponse(requestId,"SNAPSHOT_UNAVAILABLE","No completed event snapshot is available");
            response["request_id"]=requestId;response["protocol_version"]=PROTOCOL_VERSION;response["status"]="ok";
            response["data"]["events"].set(events);response["data"]["image_id"]=controlImageId();
            response["data"]["reboot_required"]=pendingConfigurationReboot();
            response["data"]["activation_state"]=configurationActivationState();
            if(response.overflowed())return makeErrorResponse(requestId,"INTERNAL_ERROR","Event response allocation failed");
            String output;serializeJson(response,output);return output;
        }
        if (operation == "get_procedures" || operation == "start_procedure" || operation == "cancel_procedure") {
            String authError;if(!requireOwnerSession(requestId,request,authError))return authError;
            const char *id=request["procedure_id"]|"";uint32_t invocation=0;
            if(operation!="get_procedures"&&(!request["procedure_id"].is<const char*>()||request["procedure_id"].as<JsonString>().size()!=strlen(id)||!*id||strlen(id)>64))return makeErrorResponse(requestId,"INVALID_REQUEST","procedure_id is required");
            if(operation=="start_procedure"){if(const char *error=startProcedure(id,invocation))return makeErrorResponse(requestId,error,!strcmp(error,"REBOOT_REQUIRED")?"Reboot the controller to activate the applied topology before running procedures":!strcmp(error,"OTA_BUSY")?"Wait for the firmware upgrade to finish":!strcmp(error,"PROCEDURE_BUSY")||!strcmp(error,"CHANNEL_BUSY")?"The procedure or one of its channels is busy; this request was not queued":!strcmp(error,"SNAPSHOT_UNAVAILABLE")?"No completed process image is available; inspect startup diagnostics":"Procedure could not start; inspect its state and channel ownership");}
            if(operation=="cancel_procedure"&&!cancelProcedure(id))return makeErrorResponse(requestId,"PROCEDURE_NOT_RUNNING","No running procedure with this ID");
            JsonDocument response{psramJsonAllocator()};response["request_id"]=requestId;response["protocol_version"]=PROTOCOL_VERSION;response["status"]="ok";JsonObject data=response["data"].to<JsonObject>();appendProcedures(data);data["accepted"]=true;if(invocation)data["invocation_id"]=invocation;
            String output;serializeJson(response,output);return output;
        }
        if (operation == "get_resources" || operation == "get_resource")
        {
            String authError;
            if (!requireOwnerSession(requestId, request, authError)) return authError;
            if (!productRuntimeReady() || !isConfigReady() || !isStorageReady())
                return makeErrorResponse(requestId, "RESOURCE_NOT_READY", "Resource registry or configuration is not ready.");
            const bool single = operation == "get_resource";
            if (single && (!request["resource_id"].is<const char *>() || !request["resource_id"].as<const char *>()[0]))
                return makeErrorResponse(requestId, "INVALID_REQUEST", "resource_id is required.");
            const char *wanted = request["resource_id"] | "";
            const auto &registry = productResourceRegistry();
            String saved, errorCode, errorMessage;
            uint32_t timestamp = 0;
            JsonDocument configuration{prakiva::psramJsonAllocator()};
            if (loadConfigurationJson(saved, timestamp, errorCode, errorMessage)) {
                if (deserializeJson(configuration, saved, DeserializationOption::NestingLimit(JSON_NESTING_LIMIT)))
                    return makeErrorResponse(requestId, "CONFIGURATION_INVALID", "Saved configuration cannot be parsed.");
            } else if (errorCode != "CONFIGURATION_NOT_FOUND") {
                return makeErrorResponse(requestId, errorCode.c_str(), errorMessage.c_str());
            }
            JsonObjectConst persisted = configuration["user_resources"].as<JsonObjectConst>();
            JsonDocument response{prakiva::psramJsonAllocator()};
            response["request_id"] = requestId;
            response["protocol_version"] = PROTOCOL_VERSION;
            response["status"] = "ok";
            JsonObject data = response["data"].to<JsonObject>();
            data["resource_manager_ready"] = resourceManager.ready();
            data["runtime_endpoint_count"] = resourceManager.count();
            data["product_count"] = registry.productCount();
            data["user_count"] = registry.userCount();
            data["registered_count"] = registry.instanceCount();
            data["persisted_user_count"] = persisted.size();
            data["configuration_timestamp"] = timestamp;
            JsonArray entries;
            if (!single) entries = data["resources"].to<JsonArray>();
            bool found = false;
            // Report declarations, not connectivity. The active registry is boot-owned.
            auto append = [&](const char *id, bool product, JsonObjectConst active, JsonObjectConst savedEntry) {
                if (single && strcmp(id, wanted) != 0) return;
                found = true;
                JsonObject item = single ? data["resource"].to<JsonObject>() : entries.add<JsonObject>();
                item["id"] = id;
                item["origin"] = product ? "product" : "user";
                item["registered"] = !active.isNull();
                item["persisted"] = !savedEntry.isNull();
                item["status"] = active.isNull() ? "NOT_REGISTERED" : "REGISTERED";
                if (!active.isNull()) item["active_declaration"].set(active);
                else item["active_declaration"] = nullptr;
                if (!savedEntry.isNull()) item["persisted_declaration"].set(savedEntry);
                else item["persisted_declaration"] = nullptr;
                JsonObjectConst declaration = active.isNull() ? savedEntry : active;
                item["type"] = product ? (declaration["type"] | "") : "endpoint";
                if (!declaration["direction"].isNull()) item["direction"].set(declaration["direction"]);
                if (!declaration["protocol"].isNull()) item["protocol"].set(declaration["protocol"]);
                if (!declaration["returns"].isNull()) item["returns"].set(declaration["returns"]);
                if (!product && !active.isNull()) {
                    JsonObject runtime = item["runtime"].to<JsonObject>();
                    if (!resourceManager.appendStatus(id, runtime)) item["runtime"] = nullptr;
                } else item["runtime"] = nullptr;
            };
            for (size_t i = 0; i < registry.instanceCount(); ++i) {
                JsonObjectConst active = registry.at(i);
                const char *id = active["id"] | "";
                const bool product = registry.isProductResource(id);
                append(id, product, active, product ? JsonObjectConst() : persisted[id].as<JsonObjectConst>());
            }
            for (JsonPairConst pair : persisted) {
                const char *id = pair.key().c_str();
                if (registry.find(id).isNull()) append(id, false, JsonObjectConst(), pair.value().as<JsonObjectConst>());
            }
            if (single && !found)
                return makeErrorResponse(requestId, "RESOURCE_NOT_FOUND", "Unknown resource identifier.");
            if (response.overflowed())
                return makeErrorResponse(requestId, "INTERNAL_ERROR", "Resource response allocation failed.");
            String output;
            serializeJson(response, output);
            return output;
        }

        if (operation == "get_capability")
        {
            String authError;
            if (!requireOwnerSession(requestId, request, authError))
                return authError;
            return makeGetCapabilityResponse(requestId, request);
        }

        if (operation == "get_sensor_calibration" ||
            operation == "set_sensor_calibration" ||
            operation == "clear_sensor_calibration") {
            String authError;
            if(!requireOwnerSession(requestId,request,authError)) return authError;
            return makeCalibrationResponse(requestId,request,operation);
        }

        if (operation == "get_sensor_history")
        {
            String authError;
            if (!requireOwnerSession(requestId, request, authError))
                return authError;
            return makeGetSensorHistoryResponse(requestId, request);
        }

        if (operation == "set_capability")
        {
            String authError;
            if (!requireOwnerSession(requestId, request, authError))
                return authError;
            return makeSetCapabilityResponse(requestId, request);
        }

        if (operation == "set_configuration")
        {
            if (!isConfigReady())
                return makeErrorResponse(requestId, "CONFIG_NOT_READY", "The configuration state is not initialized.");
            if (!isStorageReady())
                return makeErrorResponse(requestId, "STORAGE_NOT_READY", "Persistent storage is not initialized.");
            return makeSetConfigurationResponse(requestId, request);
        }

        if (operation == "get_configuration")
        {
            if (!isConfigReady())
                return makeErrorResponse(requestId, "CONFIG_NOT_READY", "The configuration state is not initialized.");
            if (!isStorageReady())
                return makeErrorResponse(requestId, "STORAGE_NOT_READY", "Persistent storage is not initialized.");
            return makeGetConfigurationResponse(requestId, request);
        }

        if (operation == "get_timestamp")
        {
            if (!isTimeModuleReady())
                return makeErrorResponse(requestId, "TIME_NOT_READY", "The time module is not initialized.");
            if (!isClockValid())
                return makeErrorResponse(requestId, "TIME_INVALID", "The controller clock has not been synchronized.");
            return makeTimestampResponse(requestId);
        }

        if (operation == "get_device_info")
        {
            return makeDeviceInfoResponse(requestId);
        }

        if (operation == "get_setup_status")
        {
            if (!isConfigReady())
            {
                return makeErrorResponse(
                    requestId,
                    "CONFIG_NOT_READY",
                    "The configuration state is not initialized.");
            }
            return makeSetupStatusResponse(requestId);
        }

        if (operation == "claim_controller")
        {
            if (!isConfigReady())
                return makeErrorResponse(requestId, "CONFIG_NOT_READY", "The configuration state is not initialized.");
            return makeClaimResponse(requestId, request);
        }

        if (operation == "authenticate_owner")
        {
            if (!isConfigReady())
                return makeErrorResponse(requestId, "CONFIG_NOT_READY", "The configuration state is not initialized.");
            return makeAuthenticateResponse(requestId, request);
        }

        if(operation=="get_authentication_result")return makePollAuthenticationResponse(requestId,request);

        if (operation == "change_owner_password")
            return makeChangeOwnerPasswordResponse(requestId, request);

        if (operation == "validate_session")
        {
            if (!isConfigReady())
                return makeErrorResponse(requestId, "CONFIG_NOT_READY", "The configuration state is not initialized.");
            return makeValidateSessionResponse(requestId, request);
        }

        if (operation == "logout")
        {
            if (!isConfigReady())
                return makeErrorResponse(requestId, "CONFIG_NOT_READY", "The configuration state is not initialized.");
            return makeLogoutResponse(requestId, request);
        }

        if (operation == "hello_world")
        {
            if (!isConfigReady())
                return makeErrorResponse(requestId, "CONFIG_NOT_READY", "The configuration state is not initialized.");
            return makeHelloWorldResponse(requestId, request);
        }

        if (operation == "get_wifi_status")
        {
            if (!isConfigReady())
                return makeErrorResponse(requestId, "CONFIG_NOT_READY", "The configuration state is not initialized.");
            JsonVariantConst tokenValue = request["session_token"];
            if (!tokenValue.is<const char *>() || !isOwnerSessionValid(tokenValue.as<String>()))
                return makeErrorResponse(requestId, "UNAUTHENTICATED", "A valid owner session is required for this operation.");
            return makeWifiStatusResponse(requestId);
        }

        if (operation == "set_wifi_config")
        {
            if (!isConfigReady())
                return makeErrorResponse(requestId, "CONFIG_NOT_READY", "The configuration state is not initialized.");
            return makeSetWifiResponse(requestId, request);
        }

        if (operation == "reboot_controller")
        {
            if (!isConfigReady())
                return makeErrorResponse(requestId, "CONFIG_NOT_READY", "The configuration state is not initialized.");
            String authError;
            if (!requireOwnerSession(requestId, request, authError))
                return authError;
            JsonDocument response{prakiva::psramJsonAllocator()};
            response["request_id"] = requestId;
            response["protocol_version"] = PROTOCOL_VERSION;
            response["status"] = "ok";
            JsonObject data = response["data"].to<JsonObject>();
            data["reconnect_required"] = true;
            data["reboot_scheduled"] = true;
            String output;
            serializeJson(response, output);
            scheduleControllerReboot();
            return output;
        }

        if (operation == "factory_reset_controller")
        {
            if (!isConfigReady())
                return makeErrorResponse(requestId, "CONFIG_NOT_READY", "The configuration state is not initialized.");
            String authError;
            if (!requireOwnerSession(requestId, request, authError))
                return authError;
            // Require a deliberate, exact confirmation in addition to the authenticated session.
            if (!request["confirmation"].is<const char *>() ||
                request["confirmation"].as<String>() != "ERASE EVERYTHING")
                return makeErrorResponse(requestId, "CONFIRMATION_REQUIRED", "Enter ERASE EVERYTHING to confirm factory reset.");
            if (!scheduleControllerFactoryReset())
                return makeErrorResponse(requestId, "RESET_IN_PROGRESS", "Factory reset is already scheduled.");
            JsonDocument response{prakiva::psramJsonAllocator()};
            response["request_id"] = requestId;
            response["protocol_version"] = PROTOCOL_VERSION;
            response["status"] = "ok";
            JsonObject data = response["data"].to<JsonObject>();
            data["factory_reset_scheduled"] = true;
            data["reconnect_required"] = true;
            String output;
            serializeJson(response, output);
            return output;
        }

        if (operation == "reset_controller")
        {
            if (!isConfigReady())
                return makeErrorResponse(requestId, "CONFIG_NOT_READY", "The configuration state is not initialized.");
            return makeResetResponse(requestId, request);
        }

        if (operation == "get_time_status")
        {
            if (!isConfigReady())
                return makeErrorResponse(requestId, "CONFIG_NOT_READY", "The configuration state is not initialized.");
            String authError;
            if (!requireOwnerSession(requestId, request, authError))
                return authError;
            if (!isTimeModuleReady())
                return makeErrorResponse(requestId, "TIME_NOT_READY", "The time module is not initialized.");
            return makeTimeStatusResponse(requestId);
        }

        if (operation == "sync_time_phone")
        {
            if (!isConfigReady())
                return makeErrorResponse(requestId, "CONFIG_NOT_READY", "The configuration state is not initialized.");
            if (!isTimeModuleReady())
                return makeErrorResponse(requestId, "TIME_NOT_READY", "The time module is not initialized.");
            return makeTimeSyncResponse(requestId, request, false);
        }

        if (operation == "sync_time_ntp")
        {
            if (!isConfigReady())
                return makeErrorResponse(requestId, "CONFIG_NOT_READY", "The configuration state is not initialized.");
            if (!isTimeModuleReady())
                return makeErrorResponse(requestId, "TIME_NOT_READY", "The time module is not initialized.");
            return makeTimeSyncResponse(requestId, request, true);
        }

        if (operation == "set_schedule_offset")
        {
            if (!isConfigReady())
                return makeErrorResponse(requestId, "CONFIG_NOT_READY", "The configuration state is not initialized.");
            if (!isTimeModuleReady())
                return makeErrorResponse(requestId, "TIME_NOT_READY", "The time module is not initialized.");
            return makeSetScheduleOffsetResponse(requestId, request);
        }

        return makeErrorResponse(
            requestId,
            "UNSUPPORTED_OPERATION",
            "The requested operation is not supported.");
    }

} // namespace prakiva
