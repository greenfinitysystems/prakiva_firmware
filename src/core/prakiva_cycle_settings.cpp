#include "core/prakiva_cycle_settings.h"
#include <Preferences.h>
#include <atomic>
#include <algorithm>
namespace prakiva {
namespace {
uint32_t getInterval(const char *key) {
    Preferences p;
    if (!p.begin("prakiva_http", true)) return DEFAULT_REMOTE_HTTP_INTERVAL_SECONDS;
    uint32_t value = p.getUInt(key, DEFAULT_REMOTE_HTTP_INTERVAL_SECONDS);
    p.end();
    return value >= MIN_REMOTE_HTTP_INTERVAL_SECONDS && value <= MAX_REMOTE_HTTP_INTERVAL_SECONDS ? value : DEFAULT_REMOTE_HTTP_INTERVAL_SECONDS;
}
}
uint32_t remoteSensorIntervalSeconds() { return getInterval("sensor_s"); }
namespace {
struct EndpointTiming {
    std::atomic<uint32_t> outgoing{5},incoming{1};
    EndpointTiming() {
        Preferences p;
        if(p.begin("prakiva_http",true)) {
            uint32_t out=p.getUInt("out_s",std::max(p.getUInt("sensor_s",5),p.getUInt("actuator_s",5)));
            uint32_t in=p.getUInt("in_s",1);p.end();
            outgoing=out>=1&&out<=3600?out:5;incoming=in>=1&&in<=3600?in:1;
        }
    }
};
EndpointTiming &endpointTiming(){static EndpointTiming value;return value;}
struct ControllerTiming {
    std::atomic<uint32_t> seconds{1};
    ControllerTiming() {
        Preferences p;
        if(p.begin("prakiva_cycle",true)) {
            const uint32_t value=p.getUInt("seconds",1);p.end();
            if(value>=MIN_CONTROLLER_CYCLE_SECONDS&&value<=MAX_CONTROLLER_CYCLE_SECONDS)seconds=value;
        }
    }
};
ControllerTiming &controllerTiming(){static ControllerTiming value;return value;}
}
uint32_t outEndpointFloodSeconds(){return endpointTiming().outgoing.load();}
uint32_t inEndpointFloodSeconds(){return endpointTiming().incoming.load();}
bool setEndpointFloodControls(uint32_t outSeconds,uint32_t inSeconds,String &error) {
    if(outSeconds<1||outSeconds>3600||inSeconds<1||inSeconds>3600){error="Endpoint flood controls must be between 1 and 3600 seconds";return false;}
    auto &timing=endpointTiming();Preferences p;
    if(!p.begin("prakiva_http",false)){error="Cannot open endpoint timing settings";return false;}
    bool ok=p.putUInt("out_s",outSeconds)==sizeof(uint32_t)&&p.putUInt("in_s",inSeconds)==sizeof(uint32_t);p.end();
    if(ok){timing.outgoing=outSeconds;timing.incoming=inSeconds;}else error="Cannot persist endpoint flood controls";
    return ok;
}
uint32_t controllerCycleSeconds() {
    return controllerTiming().seconds.load();
}
bool setControllerCycleSeconds(uint32_t seconds, String &error) {
    if (seconds < MIN_CONTROLLER_CYCLE_SECONDS || seconds > MAX_CONTROLLER_CYCLE_SECONDS) {
        error = "controller_cycle_seconds must be between 1 and 60";
        return false;
    }
    auto &timing=controllerTiming();
    Preferences p;
    if (!p.begin("prakiva_cycle", false)) { error = "Cannot open cycle settings"; return false; }
    const bool ok = p.putUInt("seconds", seconds) == sizeof(uint32_t);
    p.end();
    if (!ok) error = "Cannot persist cycle settings";
    else timing.seconds=seconds;
    return ok;
}
void addControllerCycleStatus(JsonObject data) {
    data["controller_cycle_seconds"] = controllerCycleSeconds();
    data["minimum_seconds"] = MIN_CONTROLLER_CYCLE_SECONDS;
    data["maximum_seconds"] = MAX_CONTROLLER_CYCLE_SECONDS;
    data["out_endpoint_flood_control_seconds"] = outEndpointFloodSeconds();
    data["in_endpoint_flood_control_seconds"] = inEndpointFloodSeconds();
    data["endpoint_interval_minimum_seconds"] = MIN_REMOTE_HTTP_INTERVAL_SECONDS;
    data["endpoint_interval_maximum_seconds"] = MAX_REMOTE_HTTP_INTERVAL_SECONDS;
}
}
