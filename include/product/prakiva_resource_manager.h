#pragma once
#include "core/prakiva_psram_allocator.h"
#include "core/prakiva_psram_object.h"
#include <Arduino.h>
#include <ArduinoJson.h>
#include "product/prakiva_resource_registry.h"

namespace prakiva {
// Boot-owned endpoints. Only OUT endpoints own network workers; all consumers read caches.
class ResourceManager {
public:
    bool begin(const ResourceRegistry &registry);
    // One acquisition opportunity per completed controller cycle. Never blocks on I/O.
    void acquisitionCycle();
    bool outBusy() const;
    // Entry succeeds only when every queued/running OUT request is drained.
    bool pauseForDebug();
    void resumeAfterDebug();
    void beginDebugAcquisition();
    bool finishDebugAcquisition();
    void cancelDebugAcquisition();
    const char *submitDebugRequest(const char *id,JsonObjectConst frozenRequest);
    void appendDiagnostics(JsonArray target) const;
    void printDiagnostics() const;
    bool ready() const { return _ready; }
    size_t count() const { return _count; }
    bool appendStatus(const char *id, JsonObject target) const;
    // Copies a coherent result; never performs network I/O.
    const char *submitCommand(const char *id, JsonVariantConst value, uint32_t &sequence, JsonVariantConst arguments = JsonVariantConst());
    JsonObjectConst incomingDeclaration(const char *path) const;
    int admitIncoming(const char *path, uint32_t &retryMs);
    int receive(const char *path, const char *protocol, const char *key, const String &body, JsonDocument &response, uint32_t &retryMs, bool admitted = false);
    int receiveTransport(const char *id,const char *protocol,const String &body,JsonDocument &response,uint32_t &retryMs);
    void retireIncoming(JsonObjectConst configuration);
    bool readNumeric(const char *id, const char *field, double &value, uint32_t &timestamp) const;
    // Owner-loop transport loss invalidates caches and acknowledgements for this peer.
    void invalidateTransportConnection(const char *transportId,const char *connectionId);
    bool commandCompleted(const char *id, uint32_t sequence, bool &success) const;
    // Copy optional script status and usable business values under the same lock; no I/O.
    bool copyValues(const char *id, JsonDocument &target, uint32_t *timestamp = nullptr, JsonObject status = JsonObject(), JsonObject sample = JsonObject()) const;
private:
    enum class Direction : uint8_t { In, Out };
    struct Entry {
        const char *id = nullptr;
        ResourceManager *owner = nullptr;
        JsonObjectConst declaration;
        Direction direction = Direction::In;
        SemaphoreHandle_t mutex = nullptr;
        TaskHandle_t task = nullptr;
        bool busy = false, attempted = false, succeeded = false, valid = false;
        bool receivedSample = false;
        uint32_t acceptedIncoming=0;
        uint32_t lastAttempt = 0, lastSuccess = 0, sampleTime = 0, sampleSequence = 0, lastPoll = 0;
        bool polled = false;
        bool retired = false;
        uint64_t receivedAtMs = 0;
        int httpCode = -1;
        const char *state = "NOT_STARTED";
        JsonDocument values{prakiva::psramJsonAllocator()};
        uint64_t attempts = 0, successes = 0, failures = 0, timeouts = 0;
        uint32_t lastDuration = 0, maxDuration = 0;
        String pendingArguments;
        String pendingDebugRequest;
        uint32_t connectionGeneration = 0;
        uint32_t sequence = 0;
        uint32_t completedSequence = 0;
        bool completedSuccess = false, automatic = false;
        const char *commandStatus = "NONE";
    };
    int admitEntry(Entry &entry,uint32_t &retryMs);
    int receiveEntry(Entry &entry,const char *protocol,const char *key,const String &body,JsonDocument &response,uint32_t &retryMs,bool admitted,bool authenticated);
    static void taskEntry(void *context);
    static void runOut(Entry &entry);
    bool reserveOutgoing(Entry &entry);
    bool fresh(const Entry &entry) const;
    SemaphoreHandle_t _gate = nullptr;
    uint32_t _lastOut = 0, _lastIn = 0;
    bool _sentOut = false, _receivedIn = false;
    size_t _nextOut = 0;
    struct Entries { Entry values[MAX_RESOURCE_INSTANCES]; };
    PsramObject<Entries> _entries;
    size_t _count = 0;
    bool _ready = false;
    bool _debugPaused=false, _debugAcquiring=false; // Protected by _gate for worker reads.
};
extern ResourceManager resourceManager;
}
