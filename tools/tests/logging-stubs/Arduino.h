#pragma once
#include <cstdarg>
#include <cstdio>
#include <string>
struct LogSerial {
    std::string text;
    void printf(const char *format,...) __attribute__((format(printf,2,3))) {
        char buffer[256];va_list arguments;va_start(arguments,format);
        vsnprintf(buffer,sizeof(buffer),format,arguments);va_end(arguments);text+=buffer;
    }
};
extern LogSerial Serial;
