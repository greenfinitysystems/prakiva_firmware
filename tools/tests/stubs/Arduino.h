#pragma once
#include <string>
#include <cstdlib>
#include <cstdio>
#include <cstdint>
class String {
    std::string value_;
public:
    String()=default;
    String(const char *value):value_(value?value:""){}
    String(double value,unsigned char places){char text[80];snprintf(text,sizeof(text),"%.*f",int(places),value);value_=text;}
    const char *c_str() const{return value_.c_str();}
    bool isEmpty() const{return value_.empty();}
    size_t length() const{return value_.size();}
    bool operator!=(const char *other) const{return value_!=other;}
    bool operator==(const char *other) const{return value_==other;}
    double toDouble() const{return std::strtod(value_.c_str(),nullptr);}
};
uint32_t millis();
