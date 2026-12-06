#pragma once
#include "core/prakiva_psram_allocator.h"
#include <vector>
namespace prakiva {
class FakeResourceManager {
public:
    bool busy=false,success=true;uint32_t sequence=0;std::vector<double> submitted;
    const char *submitCommand(const char *,JsonVariantConst command,uint32_t &out) {
        if(busy)return "BUSY";submitted.push_back(command.as<double>());out=++sequence;busy=true;return nullptr;
    }
    bool commandCompleted(const char *,uint32_t requested,bool &ok) {
        ok=requested==sequence&&success;return !busy;
    }
};
extern FakeResourceManager resourceManager;
}
