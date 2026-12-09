#pragma once
#include <ArduinoJson.h>
#include <cmath>
#include <cstdint>
#include <cstring>
namespace prakiva {
struct InputFailureState { bool failing=false; uint32_t since=0; };
inline bool validInputFailurePolicy(JsonObjectConst policy) {
    if(policy["failure_mode"].isUnbound())return true; // Legacy policy: hold.
    const char *mode=policy["failure_mode"]|"";
    if(!strcmp(mode,"hold"))return true;
    if(strcmp(mode,"safe"))return false;
    const double grace=policy["failure_grace_seconds"]|NAN,safe=policy["safe_value"]|NAN;
    return std::isfinite(grace)&&grace>=0&&grace<=3600&&floor(grace)==grace&&std::isfinite(safe)&&safe>=0&&safe<=1;
}
inline bool inputFailureCommand(JsonObjectConst policy,uint32_t now,InputFailureState &state,double &command) {
    if(!state.failing){state.failing=true;state.since=now;}
    if(strcmp(policy["failure_mode"]|"hold","safe")||!validInputFailurePolicy(policy))return false;
    if(uint32_t(now-state.since)<policy["failure_grace_seconds"].as<uint32_t>()*1000UL)return false;
    command=policy["safe_value"].as<double>();return true;
}
}
