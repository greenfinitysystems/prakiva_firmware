#pragma once
#include <string>
#include <cstring>
#include <cstdlib>
#include <cstdint>
#include <cstdio>
#define ARDUINOJSON_ENABLE_ARDUINO_STRING 1
#define ARDUINOJSON_ENABLE_ARDUINO_STREAM 0
#define ARDUINOJSON_ENABLE_ARDUINO_PRINT 0
class String {
    std::string value;
public:
    String()=default;String(const char *s):value(s?s:""){}String(const std::string &s):value(s){}
    const char *c_str()const{return value.c_str();}size_t length()const{return value.size();}bool isEmpty()const{return value.empty();}
    bool concat(const char *data,size_t n){value.append(data,n);return true;}
    bool concat(const char *data){value+=data;return true;}
};
struct HostSerial {template<class... Args>void printf(const char *,Args...){} };
extern HostSerial Serial;
uint32_t millis();
struct HostMutex {bool locked=false;};using SemaphoreHandle_t=HostMutex*;
using TaskHandle_t=void*;
constexpr int pdTRUE=1,pdFALSE=0,pdPASS=1;constexpr uint32_t portMAX_DELAY=0xffffffffU;
inline uint32_t pdMS_TO_TICKS(uint32_t n){return n;}
inline SemaphoreHandle_t xSemaphoreCreateMutex(){return new HostMutex;}
inline int xSemaphoreTake(SemaphoreHandle_t m,uint32_t){if(m->locked)return pdFALSE;m->locked=true;return pdTRUE;}
inline void xSemaphoreGive(SemaphoreHandle_t m){m->locked=false;}
int xTaskCreatePinnedToCore(void(*fn)(void*),const char*,uint32_t,void*,int,TaskHandle_t*,int);
uint32_t ulTaskNotifyTake(int,uint32_t);
inline void xTaskNotifyGive(TaskHandle_t){}
inline unsigned uxTaskGetStackHighWaterMark(TaskHandle_t){return 4096;}
