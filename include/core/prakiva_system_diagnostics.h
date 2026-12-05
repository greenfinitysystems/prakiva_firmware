#pragma once
#include <ArduinoJson.h>
#include <stdint.h>
namespace prakiva {
void beginSystemDiagnostics();
void recordControlDuration(uint64_t us);
void recordLoopDuration(uint64_t us);
void printSystemDiagnosticsPeriodically();
void appendSystemDiagnostics(JsonObject target);
}
