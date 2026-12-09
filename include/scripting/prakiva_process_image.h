#pragma once
#include <ArduinoJson.h>
#include <cstdint>
#include <string>
#include <cstring>
namespace prakiva {
inline bool sampleUsable(bool valid,bool ageKnown,uint64_t now,uint64_t capturedAt,uint32_t lifetimeMs) {
    const uint64_t age=now>=capturedAt?now-capturedAt:0;
    return valid&&(!ageKnown||!lifetimeMs||age<lifetimeMs);
}
// Existing scopes: sensors=1, functions=2, resources=3, actuators=4.
inline uint8_t snapshotChildScope(unsigned handle,uint8_t parent,const char *key) {
    if(handle==0) return !strcmp(key,"sensors")?1:!strcmp(key,"functions")?2:!strcmp(key,"resources")?3:!strcmp(key,"actuators")?4:!strcmp(key,"status")?5:0;
    return parent==5&&!strcmp(key,"endpoints")?6:0;
}
inline bool snapshotEndpointAccess(uint8_t scope,const char *key,bool declared) {
    return (scope!=3&&scope!=6)||declared||(scope==3&&!strncmp(key,"local:",6));
}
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
