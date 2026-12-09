#ifdef NDEBUG
#undef NDEBUG
#endif
#include "product/prakiva_actuator_dispatcher.h"
#include "components/core/prakiva_actuator_driver.h"
#include <cassert>
#include <cstdio>
#include <cmath>
using namespace prakiva;
class Driver:public IActuatorDriver {
public:
    NumericValue received;unsigned calls=0;bool accept=true;
    bool begin()override{return true;}ComponentStatus status()const override{return ComponentStatus::Ready;}
    bool get(NumericValue &value)override{value=received;return true;}
    bool set(const NumericValue &value)override{received=value;++calls;return accept;}
};
int main(){
    Driver driver;CapabilityChannelResolution channel;channel.status=CapabilityResolutionStatus::Operational;channel.kind="actuator";channel.declaredValueType="analog";channel.component=&driver;channel.hasMinimum=channel.hasMaximum=true;channel.minimum=-20;channel.maximum=20;
    NumericValue command;command.valueType=ValueType::Float64;
    for(const char *value:{"0.25","0","1","-3","7"}){command.numericValue=value;assert(dispatchActuatorCommand(channel,command));double normalized=std::fmax(0,std::fmin(1,std::strtod(value,nullptr)));assert(driver.received.numericValue.toDouble()==-20+40*normalized);}
    for(const char *value:{"nan","inf","","0.1junk"}){command.numericValue=value;unsigned count=driver.calls;assert(!dispatchActuatorCommand(channel,command));assert(driver.calls==count);}
    command.numericValue="1";command.valueType=ValueType::Int32;assert(!dispatchActuatorCommand(channel,command));
    channel.declaredValueType="binary";channel.minimum=0;channel.maximum=1;command.valueType=ValueType::Float64;
    command.numericValue="0.000000001";assert(dispatchActuatorCommand(channel,command));assert(driver.received.numericValue.toDouble()==1&&driver.received.valueType==ValueType::UInt32);
    command.numericValue="-1";assert(dispatchActuatorCommand(channel,command));assert(driver.received.numericValue.toDouble()==0);
    channel.declaredValueType="trigger";command.valueType=ValueType::UInt32;command.numericValue="1";assert(dispatchActuatorCommand(channel,command));assert(driver.received.valueType==ValueType::UInt32);
    driver.accept=false;assert(!dispatchActuatorCommand(channel,command));channel.status=CapabilityResolutionStatus::ComponentNotReady;unsigned count=driver.calls;assert(!dispatchActuatorCommand(channel,command));assert(driver.calls==count);
    puts("Production channel dispatcher: float-only input, finite checks, clipping, physical scaling, binary positive-ON, unchanged trigger and driver refusal passed.");
}

namespace prakiva { bool procedureCommandAllowed(const char *,const char *,uint32_t){return true;} bool procedureNeedsRefresh(const char *,const char *){return false;} void procedureCommandAccepted(const char *,const char *,uint32_t){} }
