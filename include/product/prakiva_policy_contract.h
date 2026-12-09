#pragma once
#include <ArduinoJson.h>
#include <string>
namespace prakiva {
bool validateCurveDeclarations(JsonObjectConst configuration,JsonArrayConst capabilities,std::string &error);
}
