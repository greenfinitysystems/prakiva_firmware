#pragma once
#include <cstdint>
constexpr int INPUT_PULLUP=2,OUTPUT=1,HIGH=1,LOW=0;
void pinMode(int,int);void digitalWrite(int,int);int digitalRead(int);
void delay(uint32_t);void delayMicroseconds(uint32_t);
void noInterrupts();void interrupts();
