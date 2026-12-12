#pragma once
#include <ArduinoJson.h>
#include <string>
namespace prakiva {
// Open, vendor-independent GATT JSON mailbox. One complete UTF-8 JSON object per value.
constexpr const char *BLE_ENDPOINT_SERVICE="b7150001-7d61-4a97-8b57-9e4d0ec67b10";
constexpr const char *BLE_ENDPOINT_REQUEST="b7150002-7d61-4a97-8b57-9e4d0ec67b10";
constexpr const char *BLE_ENDPOINT_RESPONSE="b7150003-7d61-4a97-8b57-9e4d0ec67b10";
constexpr size_t BLE_MESSAGE_LIMIT=512;
constexpr size_t BLE_CONNECTION_LIMIT=2;
bool validateBleConfiguration(JsonObjectConst configuration,std::string &error);
}
