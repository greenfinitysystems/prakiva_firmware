#ifdef NDEBUG
#undef NDEBUG
#endif
#include "components/drivers/prakiva_remote_http_actuator_driver.h"
#include "product/prakiva_resource_manager.h"
#include <cassert>
#include <cstdlib>
#include <cstdio>
namespace {uint32_t tick=1000;}
uint32_t millis(){return tick;}
namespace prakiva {
FakeResourceManager resourceManager;
class HostAllocator:public ArduinoJson::Allocator {
public:void *allocate(size_t n)override{return malloc(n);}void deallocate(void *p)override{free(p);}void *reallocate(void *p,size_t n)override{return realloc(p,n);}
};
ArduinoJson::Allocator *psramJsonAllocator(){static HostAllocator allocator;return &allocator;}
}
int main(){using namespace prakiva;RemoteHttpActuatorDriver driver;const double safe=.123456789123;
    driver.configure(-20,20,false,safe);driver.bindResource("out");assert(driver.begin());
    NumericValue value;assert(!driver.get(value));driver.update();assert(resourceManager.submitted.size()==1&&resourceManager.submitted.back()==safe);
    resourceManager.busy=false;driver.update();assert(driver.get(value)&&value.numericValue.toDouble()==safe);
    NumericValue normal;normal.numericValue="-5.125";normal.valueType=ValueType::Float64;assert(driver.set(normal));
    resourceManager.success=false;resourceManager.busy=false;driver.update();assert(!driver.get(value));assert(resourceManager.submitted.size()==2);assert(!driver.needsCommandRefresh());
    tick=6000;driver.update();assert(resourceManager.submitted.size()==3&&resourceManager.submitted.back()==safe);
    resourceManager.success=true;resourceManager.busy=false;driver.update();assert(driver.get(value));assert(driver.needsCommandRefresh());
    assert(driver.set(normal));assert(!driver.needsCommandRefresh());static_cast<prakiva::IActuatorDriver&>(driver).retire(true);assert(!driver.set(normal));
    resourceManager.busy=false;driver.update();assert(resourceManager.submitted.back()==safe&&resourceManager.submitted.size()==5);
    resourceManager.busy=false;driver.update();assert(driver.get(value)&&value.numericValue.toDouble()==safe);assert(!driver.set(normal));
    driver.retire(false);assert(driver.set(normal));resourceManager.busy=false;driver.update();
    NumericValue tooLarge;tooLarge.numericValue="21";assert(!driver.set(tooLarge));
    RemoteHttpActuatorDriver binary;binary.configure(0,1,true,0);binary.bindResource("binary");binary.begin();NumericValue fraction;fraction.numericValue="0.5";assert(!binary.set(fraction));binary.update();resourceManager.busy=false;binary.update();assert(binary.get(value)&&value.valueType==ValueType::UInt32);
    RemoteHttpActuatorDriver removed;removed.configure(0,1,true,0);removed.bindResource("retained_destination");removed.begin();removed.update();resourceManager.busy=false;removed.update();
    NumericValue on;on.numericValue="1";on.valueType=ValueType::Float64;assert(removed.set(on));assert(!removed.setSafeState());
    resourceManager.busy=false;tick+=5000;removed.update();assert(resourceManager.submitted.back()==0);resourceManager.busy=false;removed.update();assert(removed.get(value)&&value.numericValue.toDouble()==0);
    // A peer can restart after a completed command, without any pending invocation.
    RemoteHttpActuatorDriver restarted;restarted.configure(0,1,true,0);restarted.bindResource("restarted");restarted.begin();
    restarted.update();resourceManager.busy=false;resourceManager.success=true;restarted.update();
    assert(restarted.set(on));resourceManager.busy=false;restarted.update();assert(restarted.get(value)&&value.numericValue.toDouble()==1);
    const auto beforeLoss=resourceManager.submitted.size();
    resourceManager.success=false;tick+=5000;restarted.update();
    assert(resourceManager.submitted.size()==beforeLoss+1&&resourceManager.submitted.back()==0);
    assert(!restarted.get(value));assert(!restarted.needsCommandRefresh()); // Safe delivery must finish first.
    resourceManager.success=true;resourceManager.busy=false;restarted.update();assert(restarted.needsCommandRefresh());
    assert(restarted.set(on));resourceManager.busy=false;restarted.update();assert(restarted.get(value)&&value.numericValue.toDouble()==1);
    assert(!restarted.needsCommandRefresh());
    const auto afterRecovery=resourceManager.submitted.size();restarted.update();assert(resourceManager.submitted.size()==afterRecovery); // No periodic write loop.
    puts("Remote peer restart passed: revoked completed acknowledgement, safe-first recovery, unchanged ON reassertion and no repeated writes.");
    puts("Production remote actuator: startup safe command, signed range, failure invalidation/retry, fractional safe value and retirement command interlock passed.");
}
