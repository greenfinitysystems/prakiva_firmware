#include "transports/prakiva_http_contract.h"
#include "product/prakiva_endpoint_contract.h"
namespace prakiva {
bool validateHttpEndpointTransport(JsonObjectConst r,std::string &error) {
    const auto fail=[&](const char *reason){error=reason;return false;};
    if(r["direction"]=="in") {
        const std::string path=r["path"]|"",secret=r["secret_key"]|"";
        if(path.size()<2||path.size()>65||path[0]!='/'||!endpointIdentifier(path.c_str()+1)||path=="/health"||path=="/api")return fail("invalid or reserved incoming path");
        if(secret.empty()||secret.size()>128)return fail("incoming endpoint requires a secret key (1-128 bytes)");
    }
    if(!r["ble"].isUnbound())return fail("BLE connection settings apply only to BLE OUT endpoints");
    if(r["direction"]=="out") {
        JsonVariantConst headers=r["request"]["headers"];
        if(!headers.isUnbound()&&(!headers.is<JsonObjectConst>()||headers.size()>8||measureJson(headers)>1024))return fail("invalid HTTP headers");
        for(JsonPairConst header:headers.as<JsonObjectConst>()) {
            std::string name=header.key().c_str(),lower=name;
            for(char &c:lower)if(c>='A'&&c<='Z')c+=32;
            if(name.empty()||name.size()>64||lower=="host"||lower=="connection"||lower=="content-length"||lower=="content-type"||lower=="transfer-encoding"||!header.value().is<const char *>()||strlen(header.value().as<const char *>())>256)return fail("reserved or invalid HTTP header");
            for(unsigned char c:name)if(!((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='-'))return fail("invalid HTTP header name");
            for(const char *c=header.value().as<const char *>();*c;++c)if(static_cast<unsigned char>(*c)<32||*c==127)return fail("invalid HTTP header value");
            for(JsonPairConst other:headers.as<JsonObjectConst>()) {
                std::string candidate=other.key().c_str();if(candidate==name)continue;
                for(char &c:candidate)if(c>='A'&&c<='Z')c+=32;
                if(candidate==lower)return fail("duplicate HTTP header");
            }
        }
        const std::string uri=r["endpoint_uri"]|"";
        if(uri.size()<=7||uri.size()>256||uri.rfind("http://",0)!=0)return fail("invalid HTTP endpoint URI");
        for(unsigned char c:uri)if(c<=32)return fail("invalid URI whitespace");
    }
    return true;
}
}
