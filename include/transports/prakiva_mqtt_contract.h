#pragma once
#include <ArduinoJson.h>
#include <string>
namespace prakiva {
constexpr unsigned MQTT_CONNECTION_LIMIT=2;
constexpr unsigned MQTT_PAYLOAD_LIMIT=1024;
bool validateMqttEndpointTransport(JsonObjectConst,std::string &);
bool validateMqttConfiguration(JsonObjectConst,std::string &);
}
