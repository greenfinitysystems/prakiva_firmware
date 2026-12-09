#pragma once
#include <ArduinoJson.h>
#include <stdint.h>
#include "core/prakiva_loop_profile.h"
namespace prakiva {
void beginSystemDiagnostics();
void recordControlDuration(uint64_t us);
void beginLoopTiming(uint64_t nowUs);
void markLoopStage(LoopStage stage);
void recordNetworkPhase(NetworkPhase phase,uint64_t us);
void beginHttpTiming();
void endHttpTiming();
void identifyHttpHandler(HttpHandlerKind kind);
void recordApiOperation(const char *operation);
class ScopedNetworkTiming {
    NetworkPhase phase;uint64_t started;
public:
    explicit ScopedNetworkTiming(NetworkPhase phase);
    ~ScopedNetworkTiming();
    ScopedNetworkTiming(const ScopedNetworkTiming&)=delete;
    ScopedNetworkTiming &operator=(const ScopedNetworkTiming&)=delete;
};
class ScopedHttpHandlerTiming {
public:
    explicit ScopedHttpHandlerTiming(HttpHandlerKind kind);
    ~ScopedHttpHandlerTiming();
    ScopedHttpHandlerTiming(const ScopedHttpHandlerTiming&)=delete;
    ScopedHttpHandlerTiming &operator=(const ScopedHttpHandlerTiming&)=delete;
};
void recordLoopDuration(uint64_t us);
void printSystemDiagnosticsPeriodically();
void appendSystemDiagnostics(JsonObject target);
}
