#pragma once
#include <ArduinoJson.h>
#include <cstring>

namespace prakiva {
// Borrowed, boot-only views. The driver owns any settings it retains.
struct ComponentConfiguration {
    JsonObjectConst definition;
    JsonArrayConst resources;
    JsonArrayConst components;

    JsonObjectConst resource(const char *port) const {
        const char *id=definition["resources"][port]|"";
        if(!*id)return JsonObjectConst();
        for(JsonObjectConst item:resources)
            if(strcmp(item["id"]|"",id)==0)return item;
        return JsonObjectConst();
    }
    bool gpio(const char *port,const char *direction,int &pin) const {
        const auto entry=resource(port);
        if(entry.isNull()||strcmp(entry["type"]|"","gpio")||
            strcmp(entry["direction"]|"",direction)||!entry["gpio"].is<int>())return false;
        const int candidate=entry["gpio"].as<int>();
        // N16R8 board exclusions: straps, USB and flash/PSRAM pins.
        if(candidate<0||candidate>48||candidate==0||candidate==3||candidate==19||candidate==20||
            (candidate>=26&&candidate<=37)||candidate==45||candidate==46)return false;
        pin=candidate;return true;
    }
};
}
