#pragma once
#include <cstdint>
constexpr int INPUT = 0, ADC_11db = 3;
void pinMode(int, int);
void analogSetPinAttenuation(int, int);
uint32_t analogReadMilliVolts(int);
