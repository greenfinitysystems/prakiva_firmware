#pragma once
#include <ArduinoJson.h>
namespace prakiva {
constexpr size_t MAX_RESOURCE_INSTANCES=32;
class ResourceRegistry {
public:
    JsonDocument data;
    size_t productCount()const{return 0;}
    size_t instanceCount()const{return data.size();}
    JsonObjectConst at(size_t i)const{return data[i];}
};
}
