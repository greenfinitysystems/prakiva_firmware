#pragma once
#include "components/core/prakiva_sensor_driver.h"
namespace prakiva {
class GpioSensorDriver final:public ISensorDriver {
public:
    explicit GpioSensorDriver(bool adc):_adc(adc){}
    bool configure(const ComponentConfiguration &setup) override;
    bool begin() override;
    ComponentStatus status() const override{return _status;}
    bool get(SensorValue &reading) override;
private:
    bool _adc=false,_activeLow=false;int _gpio=-1,_pull=0;
    double _scale=1,_offset=0;String _unit;
    ComponentStatus _status=ComponentStatus::NotInitialized;
};
}
