#pragma once
#include <stdint.h>
#include <stddef.h>
#include "core/prakiva_network_profile.h"

namespace prakiva {
enum class LoopStage : uint8_t {
    Actuators, Procedures, Acquisition, HistoryRecord, HistoryFlush, Scheduler,
    WifiApi, NetworkMonitor, Reboot, Indicator, OtaHealth, Yield, Diagnostics, Count
};
constexpr size_t LOOP_STAGE_COUNT=static_cast<size_t>(LoopStage::Count);
inline const char *loopStageName(size_t stage) {
    static const char *const names[]={"actuators","procedures","acquisition","history_record",
        "history_flush","scheduler","wifi_api","network_monitor","reboot","indicator",
        "ota_health","yield","diagnostics"};
    return stage<LOOP_STAGE_COUNT?names[stage]:"unknown";
}
struct LoopIteration {
    uint64_t sample=0,startUs=0,durationUs=0;
    uint64_t stages[LOOP_STAGE_COUNT]={};
    size_t slowest=LOOP_STAGE_COUNT;
    NetworkTiming network;
};
// Fixed RAM, no allocation/logging/flash writes in the timed path.
class LoopProfile {
    uint64_t start=0,boundary=0,current[LOOP_STAGE_COUNT]={};
public:
    static constexpr uint64_t SLOW_THRESHOLD_US=100000;
    LoopIteration maximum,lastSlow;
    uint64_t slowCount=0;
    NetworkProfile network;
    void begin(uint64_t now) {start=boundary=now;for(auto &value:current)value=0;network.reset();}
    void mark(LoopStage stage,uint64_t now) {
        const size_t index=static_cast<size_t>(stage);
        if(index<LOOP_STAGE_COUNT)current[index]+=now>=boundary?now-boundary:0;
        boundary=now;
    }
    void finish(uint64_t duration,uint64_t sample) {
        const bool peak=!maximum.sample||duration>maximum.durationUs;
        const bool slow=duration>=SLOW_THRESHOLD_US;
        if(!peak&&!slow)return;
        if(slow)++slowCount;
        LoopIteration record;record.sample=sample;record.startUs=start;record.durationUs=duration;
        record.network=network.current;
        for(size_t i=0;i<LOOP_STAGE_COUNT;++i){record.stages[i]=current[i];if(current[i]&&(record.slowest==LOOP_STAGE_COUNT||current[i]>current[record.slowest]))record.slowest=i;}
        if(peak)maximum=record;
        if(slow)lastSlow=record;
    }
};
}
