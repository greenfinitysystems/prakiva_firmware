#include "transports/prakiva_mqtt_contract.h"
#include "product/prakiva_endpoint_contract.h"
#include <cstring>
namespace prakiva {namespace {
bool topicValid(const char *text){if(!text||!*text||strlen(text)>128)return false;for(const unsigned char *p=(const unsigned char*)text;*p;++p)if(*p<32||*p==127||*p=='+'||*p=='#')return false;return true;}
}
bool validateMqttEndpointTransport(JsonObjectConst r,std::string &error){
 auto fail=[&](const char *s){error=s;return false;};
 JsonObjectConst m=r["mqtt"];if(m.isNull()||!endpointIdentifier(m["connection_id"]|"")||!topicValid(m["topic"]|""))return fail("MQTT needs a saved broker connection and an exact topic (1-128 bytes, no wildcards)");
 for(JsonPairConst f:m)if(strcmp(f.key().c_str(),"connection_id")&&strcmp(f.key().c_str(),"topic")&&strcmp(f.key().c_str(),"retain")&&strcmp(f.key().c_str(),"accept_retained"))return fail("Unknown MQTT endpoint setting");
 for(const char *key:{"retain","accept_retained"})if(!m[key].isUnbound()&&!m[key].is<bool>())return fail("MQTT retain flags must be Boolean");
 for(const char *key:{"endpoint_uri","path","secret_key","response","response_function"})if(!r[key].isUnbound())return fail("MQTT uses broker authentication and topics, not route keys or request/reply");
 JsonVariantConst headers=r["request"]["headers"];if(!headers.isUnbound()&&(!headers.is<JsonObjectConst>()||headers.size()))return fail("MQTT does not use HTTP headers");
 if(r["direction"]=="out"){
  if(r["returns"].size()||r["poll_interval_seconds"].as<unsigned>())return fail("MQTT OUT publishes only; use a separate IN endpoint for incoming business data");
  if(!m["accept_retained"].isUnbound())return fail("accept_retained applies only to MQTT IN");
 }else if(!m["retain"].isUnbound())return fail("retain applies only to MQTT OUT");
 return true;
}
bool validateMqttConfiguration(JsonObjectConst c,std::string &error){
 auto fail=[&](const char *s){error=s;return false;};
 JsonVariantConst connections=c["mqtt_connections"];
 if(!connections.isUnbound()&&(!connections.is<JsonObjectConst>()||connections.size()>MQTT_CONNECTION_LIMIT))return fail("MQTT supports at most two broker connections");
 for(JsonPairConst pair:connections.as<JsonObjectConst>()){
  if(!endpointIdentifier(pair.key().c_str())||!pair.value().is<JsonObjectConst>())return fail("Invalid MQTT connection identifier");
  JsonObjectConst v=pair.value();
  for(JsonPairConst field:v){const std::string k=field.key().c_str();if(k!="name"&&k!="host"&&k!="port"&&k!="tls"&&k!="username"&&k!="password"&&k!="ca_certificate")return fail("Unknown MQTT connection setting");}
  if(!v["name"].is<const char*>()||strlen(v["name"]|"")>64||!v["host"].is<const char*>())return fail("MQTT needs a name and broker host");
  const char *host=v["host"]|"";if(!*host||strlen(host)>128)return fail("Invalid MQTT host");
  for(const unsigned char *p=(const unsigned char*)host;*p;++p)if(!((*p>='a'&&*p<='z')||(*p>='A'&&*p<='Z')||(*p>='0'&&*p<='9')||*p=='.'||*p=='-'))return fail("MQTT host must be an IPv4 address or DNS hostname, without a URL scheme");
  if(!v["port"].is<unsigned>()||v["port"].as<unsigned>()<1||v["port"].as<unsigned>()>65535||!v["tls"].is<bool>())return fail("Invalid MQTT port or TLS flag");
  for(const char *key:{"username","password","ca_certificate"})if(!v[key].isUnbound()&&!v[key].is<const char*>())return fail("MQTT credentials must be text");
  if(strlen(v["username"]|"")>128||strlen(v["password"]|"")>128||strlen(v["ca_certificate"]|"")>4096)return fail("MQTT credentials exceed their byte limit");
  if(strlen(v["password"]|"")&&!strlen(v["username"]|""))return fail("MQTT password requires a username");
  if(v["tls"].as<bool>()&&!strstr(v["ca_certificate"]|"","-----BEGIN CERTIFICATE-----"))return fail("MQTT TLS requires a trusted CA PEM; insecure TLS is unsupported");
 }
 for(JsonPairConst pair:c["user_resources"].as<JsonObjectConst>()){
  JsonObjectConst e=pair.value();if(e["protocol"]!="mqtt-json")continue;
  const char *id=e["mqtt"]["connection_id"]|"";if(connections[id].isUnbound())return fail("MQTT endpoint refers to a missing broker connection");
  if(e["direction"]=="in")for(JsonPairConst other:c["user_resources"].as<JsonObjectConst>())if(strcmp(pair.key().c_str(),other.key().c_str())&&other.value()["protocol"]=="mqtt-json"&&other.value()["direction"]=="in"&&other.value()["mqtt"]["connection_id"]==e["mqtt"]["connection_id"]&&other.value()["mqtt"]["topic"]==e["mqtt"]["topic"])return fail("An MQTT IN topic may have one endpoint per broker connection; share its cache between consumers");
 }
 return true;
}
}
