#include "core/prakiva_log.h"
#include "core/prakiva_psram_allocator.h"
#include <Arduino.h>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
namespace prakiva {
namespace {
constexpr uint32_t CAPS = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
// Keep application JSON out of internal RAM, including on allocation failure.
class PsramAllocator final : public ArduinoJson::Allocator {
public:
 void* allocate(size_t n) override { return heap_caps_malloc(n, CAPS); }
 void deallocate(void* p) override { heap_caps_free(p); }
 void* reallocate(void* p, size_t n) override { return heap_caps_realloc(p,n,CAPS); }
};
}
ArduinoJson::Allocator* psramJsonAllocator() { static PsramAllocator allocator; return &allocator; }
void logApplyMemory(const char* stage) {
#if PRAKIVA_LOG_LEVEL >= 4
 constexpr uint32_t caps = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
 PRAKIVA_LOGD("MEMORY", "%s uptime_ms=%lu stack_min_free_bytes=%u internal_free=%u internal_min=%u internal_largest=%u psram_free=%u", stage, (unsigned long)millis(), (unsigned)uxTaskGetStackHighWaterMark(nullptr), (unsigned)heap_caps_get_free_size(caps), (unsigned)heap_caps_get_minimum_free_size(caps), (unsigned)heap_caps_get_largest_free_block(caps), (unsigned)heap_caps_get_free_size(CAPS));
#else
 (void)stage;
#endif
}
}
