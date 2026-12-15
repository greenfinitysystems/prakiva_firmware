#pragma once
#include <cstdint>
constexpr int INPUT=0,OUTPUT=1,INPUT_PULLUP=2,INPUT_PULLDOWN=3,HIGH=1,LOW=0;
void pinMode(int,int);void digitalWrite(int,int);int digitalRead(int);int analogRead(int);
void analogWrite(int,uint32_t);void analogWriteResolution(int,int);void analogWriteFrequency(int,unsigned);
