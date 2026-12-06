#pragma once
#include <ArduinoJson.h>
#include <cstdint>
#include <string>
namespace prakiva {
// The metadata source may be a temporary parsed manifest. std::string adapters
// copy keys/values into the runtime document instead of borrowing char pointers.
inline void cacheSensorMetadata(JsonDocument &config,const std::string &id,const std::string &unit) {
    config["sensor_units"][id]=unit;
    config["local_resource_ids"][id]=std::string("local:")+id;
}
inline void cacheActuatorMetadata(JsonDocument &config,const std::string &id) {
    config["actuator_ids"][id]=true;
}
// Topology is fixed for this runtime's lifetime. Reuse its JSON nodes between
// acquisitions; the Lua image still receives a separate frozen copy per cycle.
inline void updateLocalResourceSample(JsonDocument &locals,const char *id,bool valid,uint32_t timestamp,double value) {
    JsonObject sample=locals[id].as<JsonObject>();
    if(sample.isNull())sample=locals[id].to<JsonObject>();
    sample["valid"]=valid;sample["timestamp"]=timestamp;
    if(valid)sample["value"]=value;
    else sample.remove("value");
}
}
