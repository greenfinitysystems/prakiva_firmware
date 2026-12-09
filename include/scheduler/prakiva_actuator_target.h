#pragma once
#include <cmath>
namespace prakiva {
inline bool channelCommand(double value,bool binary,double &command) {
    if(!std::isfinite(value))return false;
    command=value<0?0:value>1?1:value;
    if(binary)command=command>0?1:0;
    return true;
}
inline bool actuatorTarget(double outcome,double minimum,double maximum,bool binary,double &target) {
    if(!std::isfinite(outcome)||!std::isfinite(minimum)||!std::isfinite(maximum)||minimum>=maximum)return false;
    double normalized=outcome<0?0:outcome>1?1:outcome;
    target=binary?(normalized>0?1:0):minimum+normalized*(maximum-minimum);
    return std::isfinite(target);
}
}
