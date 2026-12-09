#pragma once
#include <Arduino.h>
#include <map>
inline std::map<std::string,uint32_t> hostPreferences;
inline unsigned hostPreferenceOpens=0,hostPreferenceReads=0;
inline bool hostPreferenceWriteFail=false;
class Preferences {
    std::string name;
public:
    bool begin(const char *scope,bool){++hostPreferenceOpens;name=scope;return true;}
    uint32_t getUInt(const char *key,uint32_t fallback){++hostPreferenceReads;auto found=hostPreferences.find(name+"/"+key);return found==hostPreferences.end()?fallback:found->second;}
    size_t putUInt(const char *key,uint32_t value){if(hostPreferenceWriteFail)return 0;hostPreferences[name+"/"+key]=value;return sizeof(uint32_t);}
    void end(){}
};
