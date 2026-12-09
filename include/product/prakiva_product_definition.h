#pragma once
#include <ArduinoJson.h>
#include "core/prakiva_psram_allocator.h"
namespace prakiva {
// One immutable boot-owned product document, shared by runtime and authenticated discovery.
// Views/strings stored in its indexes remain valid until reboot. Do not mutate after startup.
struct ProductDefinition { JsonDocument document{psramJsonAllocator()}; };
}
