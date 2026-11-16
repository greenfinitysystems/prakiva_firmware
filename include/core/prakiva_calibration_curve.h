#pragma once
#include <stddef.h>
#include "core/prakiva_curve_engine.h"
namespace prakiva {
struct CalibrationPoint { double raw; double reference; };
class CalibrationCurve {
public:
    static constexpr size_t MAX_USER_POINTS=16;
    bool prepare(double minimum,double maximum,const CalibrationPoint *points,size_t count);
    double correct(double raw) const;
    double error(double raw) const;
    bool ready() const {return ready_;}
private:
    HermitePoint points_[MAX_USER_POINTS+2]={};
    double tangents_[MAX_USER_POINTS+2]={};
    size_t count_=0;
    double minimum_=0,maximum_=0;
    bool ready_=false;
};
}
