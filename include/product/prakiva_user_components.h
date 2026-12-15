#pragma once
#include <ArduinoJson.h>
#include <string>
namespace prakiva {
inline bool userTopologyChanged(JsonObjectConst configuration,JsonObjectConst active) {
    for(const char *key:{"user_sensors","user_actuators","remote_actuators","user_resources","ble_connections"}) {
        JsonVariantConst proposed=configuration[key],boot=active[key];
        if(proposed.size()==0&&boot.size()==0)continue;
        if(proposed!=boot)return true;
    }
    return false;
}
inline bool userActuatorRetiring(const char *id,JsonObjectConst proposed,JsonObjectConst active) {
    if(proposed["user_actuators"][id].isUnbound())return true;
    if(proposed["user_actuators"][id]["hardware"]!=active["user_actuators"][id]["hardware"])return true;
    JsonVariantConst oldBinding=active["remote_actuators"][id],newBinding=proposed["remote_actuators"][id];
    if(oldBinding!=newBinding)return true;
    const char *resource=oldBinding["resource_id"]|"";
    const char *connection=active["user_resources"][resource]["ble"]["connection_id"]|"";
    if(*connection&&proposed["ble_connections"][connection]!=active["ble_connections"][connection])return true;
    return *resource && proposed["user_resources"][resource]!=active["user_resources"][resource];
}
bool migrateUserComponentsDocument(JsonObject configuration, JsonObjectConst product, std::string &error);
bool composeUserComponentsDocument(JsonObjectConst configuration, JsonDocument &product, std::string &error);
#if !defined(PRAKIVA_HOST_TEST)
bool prepareUserComponentSpecification(JsonObjectConst configuration, JsonDocument &product, String &error);
bool migrateUserComponents(JsonObject configuration, String &error);
#endif
}
