#include "product/prakiva_ble_contract.h"
#include <cstring>
namespace prakiva {
namespace {
bool id(const char *s){if(!s||!*s||strlen(s)>64)return false;for(size_t i=0;s[i];++i)if(!(s[i]=='_'||(s[i]>='a'&&s[i]<='z')||(s[i]>='A'&&s[i]<='Z')||(i&&s[i]>='0'&&s[i]<='9')))return false;return true;}
}
bool validateBleConfiguration(JsonObjectConst c,std::string &error){
    const auto fail=[&](const char *s){error=s;return false;};
    JsonVariantConst connections=c["ble_connections"];
    if(!connections.isUnbound()&&(!connections.is<JsonObjectConst>()||connections.size()>BLE_CONNECTION_LIMIT))return fail("BLE supports at most two saved connections");
    for(JsonPairConst pair:connections.as<JsonObjectConst>()){
        if(!id(pair.key().c_str())||!pair.value().is<JsonObjectConst>())return fail("Invalid BLE connection identifier");
        for(JsonPairConst f:pair.value().as<JsonObjectConst>())if(strcmp(f.key().c_str(),"name")&&strcmp(f.key().c_str(),"address")&&strcmp(f.key().c_str(),"address_type"))return fail("Unknown BLE connection setting");
        const char *address=pair.value()["address"]|"",*name=pair.value()["name"]|"";
        if(!pair.value()["name"].is<const char *>()||strlen(address)!=17||strlen(name)>64||!pair.value()["address_type"].is<unsigned>()||pair.value()["address_type"].as<unsigned>()>1)return fail("Invalid BLE device address/type or name");
        for(size_t i=0;i<17;++i){char x=address[i];if(i%3==2?x!=':':!((x>='0'&&x<='9')||(x>='a'&&x<='f')||(x>='A'&&x<='F')))return fail("Invalid BLE address");}
        if(pair.value()["address_type"].as<unsigned>()==1&&!(address[0]=='c'||address[0]=='C'||address[0]=='d'||address[0]=='D'||address[0]=='e'||address[0]=='E'||address[0]=='f'||address[0]=='F'))return fail("Rotating BLE addresses are unsupported; use a stable identity address");
        for(JsonPairConst other:connections.as<JsonObjectConst>())if(strcmp(other.key().c_str(),pair.key().c_str())&&strcmp(other.value()["address"]|"",address)==0)return fail("BLE device already has a saved connection");
    }
    for(JsonPairConst pair:c["user_resources"].as<JsonObjectConst>()){
        JsonObjectConst e=pair.value();if(strcmp(e["protocol"]|"","ble-json"))continue;
        if(strcmp(e["direction"]|"","out")==0){
            if(!id(e["ble"]["connection_id"]|"")||connections[e["ble"]["connection_id"].as<const char *>()].isUnbound())return fail("BLE endpoint refers to a missing saved connection");
        }
    }
    return true;
}
}
