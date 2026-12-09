#pragma once
#include <ArduinoJson.h>
#include <string>
#if !defined(PRAKIVA_HOST_TEST)
#include <Arduino.h>
#endif
namespace prakiva {
constexpr unsigned CHANNEL_COMMAND_VERSION=1;
bool validateFixedSensorSources(JsonObjectConst configuration, JsonArrayConst declarations, std::string &error);
bool migrateChannelCommands(JsonObject configuration,JsonObjectConst product,std::string &error);
#if !defined(PRAKIVA_HOST_TEST)
bool migrateChannels(JsonObject configuration,String &error);
#endif
}
