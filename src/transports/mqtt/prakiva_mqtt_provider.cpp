#include "transports/prakiva_endpoint_transport.h"
#include "transports/prakiva_mqtt_contract.h"
#include "product/prakiva_resource_manager.h"
#include "components/core/prakiva_remote_http_transport.h"
#include "core/prakiva_storage.h"
#include "core/prakiva_identity.h"
#include "core/prakiva_psram_object.h"
#include "core/prakiva_psram_allocator.h"
#include "core/prakiva_debug.h"
#include "core/prakiva_ota.h"
#include "core/prakiva_json.h"
#include <mqtt_client.h>
#include <WiFi.h>
#include <atomic>
#include <cstring>
namespace prakiva {namespace {
// IDF owns one bounded network task per configured broker. Its callbacks only copy
// into bounded PSRAM inboxes; the owner loop alone publishes endpoint values.
struct Frame {char topic[129]={};char body[MQTT_PAYLOAD_LIMIT+1]={};unsigned size=0,generation=0;bool retained=false,ready=false;};
struct BrokerData {String id,clientId;Frame assembly,inbox[4];};
struct Bulk {JsonDocument configuration{psramJsonAllocator()};BrokerData brokers[MQTT_CONNECTION_LIMIT];Frame delivery;};
struct Broker {esp_mqtt_client_handle_t client=nullptr;std::atomic<bool> connected{false},lost{false};std::atomic<unsigned> generation{0},dropped{0};unsigned subscriptions=0;};
PsramObject<Bulk> bulk;
Broker brokers[MQTT_CONNECTION_LIMIT];
SemaphoreHandle_t inboxLock=nullptr;
unsigned count=0;
bool ready=false;
void event(void *argument,esp_event_base_t,int32_t eventId,void *raw){
 auto &b=*static_cast<Broker*>(argument);const unsigned index=unsigned(&b-brokers);auto &data=bulk->brokers[index];auto *e=static_cast<esp_mqtt_event_handle_t>(raw);
 if(eventId==MQTT_EVENT_CONNECTED){
  ++b.generation;b.connected=true;
  for(JsonPairConst pair:bulk->configuration["user_resources"].as<JsonObjectConst>())if(pair.value()["protocol"]=="mqtt-json"&&pair.value()["direction"]=="in"&&data.id==String(pair.value()["mqtt"]["connection_id"]|""))esp_mqtt_client_subscribe(b.client,pair.value()["mqtt"]["topic"]|"",0);
 }else if(eventId==MQTT_EVENT_DISCONNECTED){b.connected=false;++b.generation;b.lost=true;}
 else if(eventId==MQTT_EVENT_DATA){
  if(xSemaphoreTake(inboxLock,0)!=pdTRUE){++b.dropped;return;}
  Frame &f=data.assembly;
  if(e->current_data_offset==0){f=Frame();if(e->topic_len>0&&e->topic_len<=128&&e->total_data_len>=0&&e->total_data_len<=int(MQTT_PAYLOAD_LIMIT)){memcpy(f.topic,e->topic,e->topic_len);f.generation=b.generation;f.retained=e->retain;}}
  if(!f.topic[0]||e->data_len<0||e->current_data_offset!=int(f.size)||f.size+unsigned(e->data_len)>MQTT_PAYLOAD_LIMIT){f=Frame();++b.dropped;}
  else {memcpy(f.body+f.size,e->data,e->data_len);f.size+=e->data_len;f.body[f.size]=0;
   if(f.size==unsigned(e->total_data_len)){bool stored=false;for(auto &slot:data.inbox)if(!slot.ready){slot=f;slot.ready=true;stored=true;break;}if(!stored)++b.dropped;f=Frame();}
  }
  xSemaphoreGive(inboxLock);
 }
}
bool begin(){
 if(ready)return true;
 bulk=makePsramObject<Bulk>();if(!bulk)return false;
 inboxLock=xSemaphoreCreateMutex();if(!inboxLock)return false;
 String saved,errorCode,error;uint32_t timestamp=0;
 if(!loadConfigurationJson(saved,timestamp,errorCode,error)){if(errorCode!="CONFIGURATION_NOT_FOUND")return false;saved="{}";}
 JsonDocument parsed{psramJsonAllocator()};
 if(parseConfigurationJson(parsed,saved))return false;
 saved="";
 std::string validation;if(!validateMqttConfiguration(parsed.as<JsonObjectConst>(),validation))return false;
 bulk->configuration["mqtt_connections"].set(parsed["mqtt_connections"]);
 for(JsonPairConst endpoint:parsed["user_resources"].as<JsonObjectConst>())if(endpoint.value()["protocol"]=="mqtt-json")bulk->configuration["user_resources"][endpoint.key()].set(endpoint.value());
 parsed.clear();
 if(bulk->configuration.overflowed())return false;
 for(JsonPairConst pair:bulk->configuration["mqtt_connections"].as<JsonObjectConst>()){
  auto &b=brokers[count];auto &data=bulk->brokers[count];JsonObjectConst c=pair.value();
  data.id=pair.key().c_str();unsigned hash=2166136261U;for(const char *p=data.id.c_str();*p;++p)hash=(hash^unsigned(*p))*16777619U;
  data.clientId=String("prakiva-")+String(getDeviceId()).substring(0,12)+"-"+String(hash,HEX);
  esp_mqtt_client_config_t config={};
  config.broker.address.hostname=c["host"]|"";config.broker.address.port=c["port"].as<unsigned>();
  config.broker.address.transport=(c["tls"]|false)?MQTT_TRANSPORT_OVER_SSL:MQTT_TRANSPORT_OVER_TCP;
  if(c["tls"]|false)config.broker.verification.certificate=c["ca_certificate"]|"";
  const char *username=c["username"]|"",*password=c["password"]|"";
  config.credentials.client_id=data.clientId.c_str();
  config.credentials.username=*username?username:nullptr;
  config.credentials.authentication.password=*username?password:nullptr;
  config.session.keepalive=30;config.session.protocol_ver=MQTT_PROTOCOL_V_3_1_1;
  config.network.timeout_ms=3000;config.network.reconnect_timeout_ms=10000;
  config.task.priority=1;config.task.stack_size=6144;config.buffer.size=512;config.buffer.out_size=MQTT_PAYLOAD_LIMIT+256;config.outbox.limit=2048;
  b.client=esp_mqtt_client_init(&config);if(!b.client)return false;
  if(esp_mqtt_client_register_event(b.client,MQTT_EVENT_ANY,event,&b)!=ESP_OK||esp_mqtt_client_start(b.client)!=ESP_OK)return false;
  ++count;
 }
 ready=true;return true;
}
void service(){
 if(!ready)return;
 for(unsigned index=0;index<count;++index){auto &b=brokers[index];auto &data=bulk->brokers[index];
  if(b.lost.exchange(false))resourceManager.invalidateTransportConnection("mqtt",data.id.c_str());
  // At most four frames per broker per service opportunity. No callback can run Lua.
  for(unsigned n=0;n<4;++n){
   // Frame copying and parsing use PSRAM, rather than a 1 KiB owner-loop stack buffer.
   Frame &frame=bulk->delivery;
   bool found=false;if(xSemaphoreTake(inboxLock,0)!=pdTRUE)break;
   for(auto &slot:data.inbox)if(slot.ready){frame=slot;slot.ready=false;found=true;break;}
   xSemaphoreGive(inboxLock);if(!found)break;
   if(!b.connected||frame.generation!=b.generation||debugActive()||otaActivationPending()||otaTrialPending())continue;
   if(strlen(frame.body)!=frame.size){++b.dropped;continue;}
   for(JsonPairConst pair:bulk->configuration["user_resources"].as<JsonObjectConst>()){
    JsonObjectConst declaration=pair.value();if(declaration["protocol"]!="mqtt-json"||declaration["direction"]!="in"||data.id!=String(declaration["mqtt"]["connection_id"]|"")||strcmp(frame.topic,declaration["mqtt"]["topic"]|""))continue;
    if(frame.retained&&!(declaration["mqtt"]["accept_retained"]|false)){++b.dropped;continue;}
    String body(frame.body);JsonDocument response{psramJsonAllocator()};uint32_t retry=0;
    if(resourceManager.receiveTransport(pair.key().c_str(),"mqtt-json",body,response,retry)!=200)++b.dropped;
   }
  }
 }
}
EndpointExchangeResult exchange(const EndpointExchangeRequest &request){
 EndpointExchangeResult result;result.failureState="MQTT_DISCONNECTED";
 if(!ready||WiFi.status()!=WL_CONNECTED)return result;
 const char *id=request.declaration["mqtt"]["connection_id"]|"";
 for(unsigned index=0;index<count;++index){auto &b=brokers[index];if(bulk->brokers[index].id!=id)continue;
  if(!b.connected)return result;
  const unsigned generation=b.generation;
  JsonDocument payload{psramJsonAllocator()};EndpointBackendResult built;
  if(!buildEndpointPayload(request.requestConfig,request.timeValid,request.unixTime,nullptr,nullptr,request.arguments,request.argumentSchema,payload,built)){result.failureState=built.dependencyUnavailable?"DEPENDENCY_UNAVAILABLE":"INVALID_PAYLOAD";return result;}
  String body;serializeJson(payload,body);if(body.length()>MQTT_PAYLOAD_LIMIT){result.failureState="PAYLOAD_TOO_LARGE";return result;}
  // QoS 0 intentionally has no offline outbox/replay. Worker-only bounded socket write.
  const int sent=esp_mqtt_client_publish(b.client,request.declaration["mqtt"]["topic"]|"",body.c_str(),body.length(),0,request.declaration["mqtt"]["retain"]|false);
  result.succeeded=sent>=0&&b.connected&&generation==b.generation;result.statusCode=result.succeeded?200:-1;result.failureState="MQTT_PUBLISH_FAILED";result.responseBody="{}";
  return result;
 }
 return result;
}
const char *operation(const String &name,JsonObjectConst,JsonObject target){
 if(name!="get_mqtt_status")return "UNKNOWN_OPERATION";
 target["contract_version"]=1;target["enabled"]=true;target["ready"]=ready;
 JsonObject list=target["connections"].to<JsonObject>();for(unsigned i=0;i<count;++i){JsonObject c=list[bulk->brokers[i].id].to<JsonObject>();c["connected"]=bool(brokers[i].connected);c["state"]=brokers[i].connected?"CONNECTED":"CONNECTING";c["dropped_messages"]=unsigned(brokers[i].dropped);}
 return nullptr;
}
void capabilities(JsonObject target){auto c=target["mqtt_capabilities"].to<JsonObject>();c["contract_version"]=1;c["max_connections"]=MQTT_CONNECTION_LIMIT;c["max_payload_bytes"]=MQTT_PAYLOAD_LIMIT;c["qos"]=0;c["request_reply"]=false;}
}
extern const EndpointTransportProvider mqttEndpointTransportProvider={"mqtt",begin,service,exchange,operation,capabilities};
}
