#pragma once
#include <string>
#include <cstring>
#include <cstdlib>
#include <cstdio>
#include <cstdint>
#include <cmath>
#include <ctime>
#include <algorithm>
#include <type_traits>
#define ARDUINOJSON_ENABLE_ARDUINO_STRING 1
#define ARDUINOJSON_ENABLE_ARDUINO_STREAM 0
#define ARDUINOJSON_ENABLE_ARDUINO_PRINT 0
class String {
    std::string value;
public:
    String()=default;String(const char *s):value(s?s:""){}String(const std::string &s):value(s){}
    template<class T,typename=std::enable_if_t<std::is_arithmetic_v<T>>>String(T n):value(std::to_string(n)){}
    String(double n,unsigned char places){char text[96];snprintf(text,sizeof(text),"%.*f",int(places),n);value=text;}
    const char *c_str()const{return value.c_str();}size_t length()const{return value.size();}bool isEmpty()const{return value.empty();}
    bool reserve(size_t n){value.reserve(n);return true;}
    bool concat(const char *p,size_t n){value.append(p,n);return true;}bool concat(const char *p){value+=p;return true;}
    bool operator==(const String &s)const{return value==s.value;}bool operator!=(const String &s)const{return value!=s.value;}
    bool operator==(const char *s)const{return value==s;}bool operator!=(const char *s)const{return value!=s;}
    String operator+(const String &s)const{return String(value+s.value);}String &operator+=(const String &s){value+=s.value;return *this;}
    String &operator+=(char c){value+=c;return *this;}char operator[](size_t i)const{return value[i];}
    int indexOf(const char *s)const{auto i=value.find(s);return i==std::string::npos?-1:int(i);}
    bool startsWith(const char *s)const{return value.rfind(s,0)==0;}
    int lastIndexOf(char c)const{auto i=value.rfind(c);return i==std::string::npos?-1:int(i);}
    String substring(size_t a,size_t b=std::string::npos)const{return String(value.substr(a,b==std::string::npos?b:b-a));}
    void remove(size_t a,size_t count=std::string::npos){value.erase(a,count);}
    void trim(){const auto first=value.find_first_not_of(" \t\r\n");if(first==std::string::npos){value.clear();return;}const auto last=value.find_last_not_of(" \t\r\n");value=value.substr(first,last-first+1);}
    double toDouble()const{return strtod(value.c_str(),nullptr);}
};
inline String operator+(const char *a,const String &b){return String(a)+b;}
inline size_t strlcpy(char *target,const char *source,size_t n){size_t length=strlen(source);if(n){memcpy(target,source,std::min(n-1,length));target[std::min(n-1,length)]=0;}return length;}
inline bool psramFound(){return true;}
inline tm *gmtime_r(const time_t *value,tm *target){const tm *result=std::gmtime(value);if(!result)return nullptr;*target=*result;return target;}
struct HostSerial {template<class... Args>void printf(const char *format,Args... args){std::printf(format,args...);fflush(stdout);}void println(const char *text=""){puts(text);fflush(stdout);} void println(const String &text){println(text.c_str());} };
extern HostSerial Serial;
uint32_t millis();
#ifndef PRAKIVA_HOST_REAL_RTOS
using SemaphoreHandle_t=void*;constexpr uint32_t portMAX_DELAY=0xffffffffU;constexpr int pdTRUE=1;
inline SemaphoreHandle_t xSemaphoreCreateMutex(){return reinterpret_cast<void*>(1);}
inline int xSemaphoreTake(SemaphoreHandle_t,uint32_t){return pdTRUE;}inline void xSemaphoreGive(SemaphoreHandle_t){}
#endif
