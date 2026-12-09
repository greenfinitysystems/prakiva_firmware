#pragma once
#include "OneWire.h"
using DeviceAddress=uint8_t[8];
constexpr float DEVICE_DISCONNECTED_C=-127;
inline unsigned conversionRequests=0,conversionReads=0;
inline float measuredTemperature=24;
class DallasTemperature {
public:
 explicit DallasTemperature(OneWire*){}
 void begin(){}void setWaitForConversion(bool){}void setResolution(const uint8_t*,int){}
 bool getAddress(uint8_t*,int){return true;}
 void requestTemperaturesByAddress(const uint8_t*){++conversionRequests;}
 float getTempC(const uint8_t*){++conversionReads;return measuredTemperature;}
};
