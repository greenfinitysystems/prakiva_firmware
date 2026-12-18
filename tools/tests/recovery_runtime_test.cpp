#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <Arduino.h>
#include <ArduinoJson.h>
#include "core/prakiva_recovery.h"
#include "core/prakiva_identity.h"
#include "core/prakiva_indicator.h"
#include "product/prakiva_product_runtime.h"
#include "components/core/prakiva_actuator_driver.h"
#include "core/prakiva_build_features.h"
HostSerial Serial;
namespace prakiva {
struct Allocator:ArduinoJson::Allocator{void *allocate(size_t n)override{return malloc(n);}void deallocate(void *p)override{free(p);}void *reallocate(void *p,size_t n)override{return realloc(p,n);}};
ArduinoJson::Allocator *psramJsonAllocator(){static Allocator a;return &a;}
static ComponentRegistry registry;static ProductDefinition product;static unsigned safes=0;static IndicatorFault fault=IndicatorFault::None;
ComponentRegistry &productComponentRegistry(){return registry;}
const ProductDefinition &activeProductDefinition(){return product;}
bool configurationBypassed(){return false;}bool savedConfigurationPresent(){return true;}bool recoveryArchivePresent(){return false;}bool isStorageReady(){return true;}uint32_t configurationRevision(){return 7;}
const char *getDeviceId(){return "0123456789abcdef0123456789abcdef";}
void setIndicatorFault(IndicatorFault f){fault=f;}
void bootLogFailure(const char *,const String &){}
class Output final:public IActuatorDriver{
public:bool begin()override{return true;}ComponentStatus status()const override{return ComponentStatus::Ready;}bool get(NumericValue &)override{return true;}bool set(const NumericValue &)override{return true;}bool setSafeState()override{++safes;return true;}
};
IComponent *factory(){return new Output;}
}
int main(){using namespace prakiva;
 assert(!recoveryActive()&&recoveryOperationAllowed("start_procedure"));
 assert(registry.registerFactory("fake",factory));assert(registry.create("physical","fake"));assert(registry.create("remote","fake"));assert(registry.beginAll());
 auto physical=product.document["components"].to<JsonArray>().add<JsonObject>();physical["id"]="physical";physical["component_type"]="physical_actuator";
 auto remote=product.document["components"].as<JsonArray>().add<JsonObject>();remote["id"]="remote";remote["component_type"]="remote_actuator";
 enterConfigurationRecovery("user_configuration","test","Invalid model");assert(recoveryActive()&&safes==1&&fault==IndicatorFault::AutomationConfiguration);
 enterConfigurationRecovery("product","second","Do not replace the original failure");assert(safes==1);
 
 for(const char *op:{"start_procedure","invoke_actuator","invoke_resource","set_configuration","prepare_configuration","enter_debug","debug_fetch","get_capabilities","future_operation"})assert(!recoveryOperationAllowed(op));
 for(const char *op:{"authenticate_owner","validate_session","get_recovery_status","export_recovery_configuration","repair_configuration","get_system_diagnostics","get_last_boot_log","set_wifi_config","reboot_controller","begin_ota"})assert(recoveryOperationAllowed(op));
 
 JsonDocument status;appendRecoveryStatus(status.to<JsonObject>());assert(status["active"]==true&&status["automation_stopped"]==true&&status["stage"]=="test"&&status["configuration_revision"]==7);assert(status["build"]["mandatory"][0]=="http");
 
 JsonDocument config;String error;assert(validateCompiledConfiguration(config.as<JsonObjectConst>(),error));config["ble_connections"]["peer"]["name"]="peer";
 assert(validateCompiledConfiguration(config.as<JsonObjectConst>(),error)==bool(PRAKIVA_BLE_ENABLED));config.clear();config["user_resources"]["remote"]["protocol"]="ble-json";assert(validateCompiledConfiguration(config.as<JsonObjectConst>(),error)==bool(PRAKIVA_BLE_ENABLED));
 puts("Recovery runtime passed: latched failure, physical-only safe requests, no remote action, operation allow-list, build metadata and excluded-BLE rejection.");
}
