#pragma once
#include <Arduino.h>
#include <vector>
#include <map>
inline std::map<std::string,std::vector<uint8_t>> authPreferences;
inline bool authPreferenceOpenFail=false,authPreferenceWriteFail=false;
class Preferences {
    std::string name;
    std::string key(const char *id){return name+"/"+id;}
public:
    bool begin(const char *scope,bool){name=scope;return !authPreferenceOpenFail;}
    void end(){}
    bool isKey(const char *id){return authPreferences.count(key(id));}
    bool remove(const char *id){if(authPreferenceWriteFail)return false;return authPreferences.erase(key(id))>0;}
    size_t putBytes(const char *id,const void *data,size_t n){if(authPreferenceWriteFail)return 0;auto p=static_cast<const uint8_t*>(data);authPreferences[key(id)]={p,p+n};return n;}
    size_t getBytesLength(const char *id){return authPreferences[key(id)].size();}
    size_t getBytes(const char *id,void *data,size_t n){auto &v=authPreferences[key(id)];size_t size=std::min(n,v.size());memcpy(data,v.data(),size);return size;}
    size_t putString(const char *id,const String &value){return putBytes(id,value.c_str(),value.length());}
    String getString(const char *id,const char *fallback){auto it=authPreferences.find(key(id));return it==authPreferences.end()?String(fallback):String(std::string(it->second.begin(),it->second.end()));}
    size_t putUChar(const char *id,uint8_t value){return putBytes(id,&value,1);}
    uint8_t getUChar(const char *id,uint8_t fallback){auto it=authPreferences.find(key(id));return it==authPreferences.end()||it->second.size()!=1?fallback:it->second[0];}
};
