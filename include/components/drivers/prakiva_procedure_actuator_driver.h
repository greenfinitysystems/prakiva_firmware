#pragma once
#include "components/core/prakiva_actuator_driver.h"
#include "scripting/prakiva_procedures.h"
namespace prakiva {
class ProcedureActuatorDriver final : public IActuatorDriver {
public:
    void configure(const String &id){_id=id;}
    bool begin() override{return !_id.isEmpty();}
    ComponentStatus status() const override{return _id.isEmpty()?ComponentStatus::NotInitialized:ComponentStatus::Ready;}
    bool get(NumericValue &value) override{value.numericValue=procedureRunning(_id.c_str())?"1":"0";value.valueType=ValueType::UInt32;return true;}
    bool set(const NumericValue &value) override{if(value.numericValue=="0")return !procedureRunning(_id.c_str())||cancelProcedure(_id.c_str());if(value.numericValue!="1")return false;uint32_t invocation=0;return !startProcedure(_id.c_str(),invocation);}
private:String _id;
};
}
