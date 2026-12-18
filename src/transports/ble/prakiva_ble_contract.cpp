#include "product/prakiva_ble_contract.h"
#include "transports/prakiva_ble_contract.h"
#include "product/prakiva_endpoint_contract.h"
#include <cstring>
namespace prakiva {
bool validateBleEndpointTransport(JsonObjectConst r,std::string &error) {
    const auto fail=[&](const char *reason){error=reason;return false;};
    if(r["direction"]=="in") {
        const std::string path=r["path"]|"",secret=r["secret_key"]|"";
        if(path.size()<2||path.size()>65||path[0]!='/'||!endpointIdentifier(path.c_str()+1)||path=="/health"||path=="/api")return fail("invalid or reserved incoming path");
        if(secret.empty()||secret.size()>128)return fail("incoming endpoint requires a secret key (1-128 bytes)");
    }
    if(r["direction"]=="out") {
        JsonObjectConst ble=r["ble"].as<JsonObjectConst>();
        const std::string path=ble["path"]|"",key=ble["secret_key"]|"";
        if(ble.isNull()||ble.size()!=3||!endpointIdentifier(ble["connection_id"]|"")||path.size()<2||path.size()>65||path[0]!='/'||!endpointIdentifier(path.c_str()+1)||key.empty()||key.size()>128)return fail("Invalid BLE connection, remote path or endpoint key");
        if(!r["endpoint_uri"].isUnbound()||r["request"]["headers"].size())return fail("BLE does not use HTTP URLs or headers");
    } else if(!r["ble"].isUnbound())return fail("BLE connection settings apply only to BLE OUT endpoints");
    if(r["direction"]=="in"&&measureJson(r["response"])>320)return fail("BLE response exceeds 320 bytes");
    if(r["direction"]=="out") {
        JsonVariantConst headers=r["request"]["headers"];
        if(!headers.isUnbound()&&(!headers.is<JsonObjectConst>()||headers.size()))return fail("BLE does not use HTTP headers");
    }
    return true;
}
bool validateBleConfiguration(JsonObjectConst c,std::string &error){
    const auto fail=[&](const char *s){error=s;return false;};
    JsonVariantConst connections=c["ble_connections"];
    if(!connections.isUnbound()&&(!connections.is<JsonObjectConst>()||connections.size()>BLE_CONNECTION_LIMIT))return fail("BLE supports at most two saved connections");
    for(JsonPairConst pair:connections.as<JsonObjectConst>()){
        if(!endpointIdentifier(pair.key().c_str())||!pair.value().is<JsonObjectConst>())return fail("Invalid BLE connection identifier");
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
            if(!endpointIdentifier(e["ble"]["connection_id"]|"")||connections[e["ble"]["connection_id"].as<const char *>()].isUnbound())return fail("BLE endpoint refers to a missing saved connection");
        }
    }
    return true;
}
}
