#pragma once
#include <ArduinoJson.h>
#include <stdint.h>
#include "core/prakiva_loop_profile.h"
namespace prakiva {
void beginSystemDiagnostics();
void recordControlDuration(uint64_t us);
void beginLoopTiming(uint64_t nowUs);
void markLoopStage(LoopStage stage);
void recordLoopDuration(uint64_t us);
void printSystemDiagnosticsPeriodically();
void appendSystemDiagnostics(JsonObject target);
}
