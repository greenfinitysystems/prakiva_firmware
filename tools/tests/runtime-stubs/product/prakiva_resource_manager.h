#pragma once
#include <ArduinoJson.h>
#include <Arduino.h>
namespace prakiva {
class HostResourceManager {
public:
    void acquisitionCycle() {}
    bool paused=false,acquiring=false;
    bool pauseForDebug(){if(busy)return false;paused=true;return true;}
    void resumeAfterDebug(){paused=false;acquiring=false;}
    void beginDebugAcquisition(){acquiring=true;}
    bool finishDebugAcquisition(){if(busy)return false;acquiring=false;return true;}
    void cancelDebugAcquisition(){acquiring=false;}

    const char *submitDebugRequest(const char*,JsonObjectConst request){++submissions;lastArguments="";serializeJson(request,lastArguments);acquiring=true;return nullptr;}
    bool appendStatus(const char*,JsonObject out){out["command_status"]="SUCCEEDED";out["last_http_code"]=200;return true;}
    double value=3;bool valid=true,busy=false;uint32_t sequence=1,at=0;
    unsigned copies=0;
    unsigned submissions=0;String lastArguments;
    const char *submitCommand(const char *,JsonVariantConst,uint32_t &out,JsonVariantConst arguments=JsonVariantConst()) {if(busy)return "RESOURCE_BUSY";out=++sequence;++submissions;lastArguments="";serializeJson(arguments,lastArguments);return nullptr;}
    bool copyValues(const char *,JsonDocument &values,uint32_t *timestamp=nullptr,JsonObject status=JsonObject(),JsonObject sample=JsonObject()) {
        ++copies;
        if(!status.isNull()){status["sequence"]=sequence;status["valid"]=valid;status["received"]=true;status["busy"]=busy;status["state"]=valid?"IDLE":"STALE";}
        if(!valid)return false;
        values["value"]=value;if(timestamp)*timestamp=1800000000+at/1000;
        if(!sample.isNull()){sample["sequence"]=sequence;sample["captured_at_ms"]=at;sample["freshness_limit_ms"]=5000;}
        return true;
    }
};
extern HostResourceManager resourceManager;
}
