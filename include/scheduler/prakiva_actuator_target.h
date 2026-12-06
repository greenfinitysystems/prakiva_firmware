#pragma once
#include <cmath>
namespace prakiva {
inline bool actuatorTarget(double outcome,double minimum,double maximum,bool binary,double &target) {
    if(!std::isfinite(outcome)||!std::isfinite(minimum)||!std::isfinite(maximum)||minimum>=maximum)return false;
    double normalized=outcome<0?0:outcome>1?1:outcome;
    target=binary?(normalized>=.5?1:0):std::round((minimum+normalized*(maximum-minimum))*1000)/1000;
    return std::isfinite(target);
}
}
