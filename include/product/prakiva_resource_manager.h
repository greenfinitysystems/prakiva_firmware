#pragma once
#include "core/prakiva_psram_allocator.h"
#include <Arduino.h>
#include <ArduinoJson.h>
#include "product/prakiva_resource_registry.h"

namespace prakiva {
// Boot-owned declarations; each IN worker publishes a complete result under a mutex.
class ResourceManager {
public:
    bool begin(const ResourceRegistry &registry);
    bool outBusy() const;
    void appendDiagnostics(JsonArray target) const;
    void printDiagnostics() const;
    bool ready() const { return _ready; }
    size_t count() const { return _count; }
    bool appendStatus(const char *id, JsonObject target) const;
    // Copies a coherent result; never performs network I/O.
    const char *submitCommand(const char *id, JsonVariantConst value, uint32_t &sequence);
    bool readNumeric(const char *id, const char *field, double &value, uint32_t &timestamp) const;
    bool commandCompleted(const char *id, uint32_t sequence, bool &success) const;
    bool copyValues(const char *id, JsonDocument &target, uint32_t *timestamp = nullptr) const;
private:
    enum class Direction : uint8_t { In, Out };
    struct Entry {
        const char *id = nullptr;
        JsonObjectConst declaration;
        Direction direction = Direction::In;
        SemaphoreHandle_t mutex = nullptr;
        TaskHandle_t task = nullptr;
        bool busy = false, attempted = false, succeeded = false, valid = false;
        uint32_t lastAttempt = 0, lastSuccess = 0, sampleTime = 0;
        int httpCode = -1;
        const char *state = "NOT_STARTED";
        JsonDocument values{prakiva::psramJsonAllocator()};
        uint64_t attempts = 0, successes = 0, failures = 0, timeouts = 0;
        uint32_t lastDuration = 0, maxDuration = 0;
        double command = 0;
        uint32_t sequence = 0;
        const char *commandStatus = "NONE";
    };
    static void taskEntry(void *context);
    static void run(Entry &entry);
    static void runOut(Entry &entry);
    Entry _entries[MAX_RESOURCE_INSTANCES];
    size_t _count = 0;
    bool _ready = false;
};
extern ResourceManager resourceManager;
}
