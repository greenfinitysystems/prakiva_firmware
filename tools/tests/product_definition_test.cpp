#ifdef NDEBUG
#undef NDEBUG
#endif
#include <Arduino.h>
#include <ArduinoJson.h>
#include <cassert>
#include "product/prakiva_product_definition.h"
#include "product/prakiva_product_spec_processor.h"
#include "product/prakiva_capability_resolver.h"
#include "components/core/prakiva_actuator_driver.h"
#include "components/core/prakiva_sensor_driver.h"
HostSerial Serial;
namespace prakiva {
struct Allocator:ArduinoJson::Allocator {void *allocate(size_t n)override{return malloc(n);}void *reallocate(void *p,size_t n)override{return realloc(p,n);}void deallocate(void *p)override{free(p);}};
ArduinoJson::Allocator *psramJsonAllocator(){static Allocator allocator;return &allocator;}
bool validateUserResourceCapabilities(JsonVariantConst,size_t){return true;}
}
class Probe:public prakiva::ISensorDriver {public:bool begin()override{return true;}prakiva::ComponentStatus status()const override{return prakiva::ComponentStatus::Ready;}bool get(prakiva::SensorValue&)override{return false;}};
class Relay:public prakiva::IActuatorDriver {public:bool begin()override{return true;}prakiva::ComponentStatus status()const override{return prakiva::ComponentStatus::Ready;}bool get(prakiva::NumericValue&)override{return false;}bool set(const prakiva::NumericValue&)override{return true;}};
void factories(prakiva::ComponentRegistry &registry){assert(registry.registerFactory("Probe",[]()->prakiva::IComponent*{return new Probe;}));assert(registry.registerFactory("Relay",[]()->prakiva::IComponent*{return new Relay;}));}
int main(){using namespace prakiva;
 ProductDefinition product;ComponentRegistry registry;factories(registry);
 {
  JsonDocument source{psramJsonAllocator()};assert(!deserializeJson(source,R"({"specification":{"product_id":"test"},"resources":[],"components":[{"id":"probe_driver","driver":"Probe","component_type":"sensor"},{"id":"relay_driver","driver":"Relay","component_type":"physical_actuator"}],"capabilities":[{"id":"probe","kind":"sensor","channels":[{"id":"value","valueType":"analog","min":0,"max":100,"binding":{"component_id":"probe_driver"}}]},{"id":"heater","kind":"actuator","channels":[{"id":"output","valueType":"binary","command":"state","binding":{"component_id":"relay_driver"}}]}]})"));
  const auto result=processProductSpecification(source,registry,product.document);assert(result.success&&registry.instanceCount()==2);assert(source.size()==0);
 }
 // Borrowed index strings must survive destruction of the startup source and unrelated allocations.
 CapabilityResolver resolver;assert(resolver.initialize(product,registry));
 for(int i=0;i<1000;++i){JsonDocument scratch;scratch["large"]=std::string(1024,'x');}
 char capability[]="heater",channel[]="output";auto resolved=resolver.resolve(capability,channel);assert(resolved.isOperational()&&resolved.componentId=="relay_driver"&&resolved.declaredValueType=="binary");
 assert(resolver.resolve("probe","value").componentId=="probe_driver");assert(!resolver.resolve("missing","output").isSupported());assert(resolver.channelCount()==2&&resolver.mappedChannelCount()==2);
 std::string before;serializeJson(product.document,before);JsonDocument invalid;assert(invalid.set(product.document));invalid["capabilities"][0]["channels"][0]["binding"]["component_id"]="missing";
 ComponentRegistry rejected;factories(rejected);assert(!processProductSpecification(invalid,rejected,product.document).success&&rejected.instanceCount()==0);std::string after;serializeJson(product.document,after);assert(before==after);
 puts("Canonical product: one owned PSRAM document, direct bindings, borrowed resolver string lifetime/content lookup and invalid-publication rejection passed.");
}
