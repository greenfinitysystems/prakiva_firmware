#pragma once
#include <ArduinoJson.h>
namespace prakiva {
struct DiagnosticResources {void appendDiagnostics(JsonArray){}void printDiagnostics(){}};
extern DiagnosticResources resourceManager;
}
