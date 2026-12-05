#pragma once
#include <ArduinoJson.h>
namespace prakiva {
ArduinoJson::Allocator* psramJsonAllocator();
void logApplyMemory(const char* stage);
}
