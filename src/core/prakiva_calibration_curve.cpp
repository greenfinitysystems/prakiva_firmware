#include "core/prakiva_calibration_curve.h"
#include <math.h>
namespace prakiva {
bool CalibrationCurve::prepare(double minimum,double maximum,const CalibrationPoint *points,size_t count) {
    ready_=false;count_=0;
    if(!isfinite(minimum)||!isfinite(maximum)||!(maximum>minimum)||count>MAX_USER_POINTS||(count&&!points)) return false;
    minimum_=minimum;maximum_=maximum;
    points_[0]={minimum,0.0};
    for(size_t i=0;i<count;++i) {
        const double x=points[i].raw,y=points[i].reference;
        if(!isfinite(x)||!isfinite(y)||!(x>minimum)||!(x<maximum)||y<=minimum||y>=maximum) return false;
        HermitePoint p{x,y-x};
        size_t j=i+1;
        while(j>1 && points_[j-1].x>p.x) {points_[j]=points_[j-1];--j;}
        points_[j]=p;
    }
    points_[count+1]={maximum,0.0};count_=count+2;
    for(size_t i=1;i<count_;++i) if(!(points_[i].x-points_[i-1].x>1e-9)) return false;
    ready_=PrakivaCurveEngine::prepareTangents(points_,count_,tangents_);
    return ready_;
}
double CalibrationCurve::error(double raw) const {
    if(!ready_||!isfinite(raw)||raw<=minimum_||raw>=maximum_) return 0.0;
    double result=0.0;
    return PrakivaCurveEngine::evaluate(points_,tangents_,count_,raw,result)?result:0.0;
}
double CalibrationCurve::correct(double raw) const {
    if (!ready_ || !isfinite(raw)) return raw;
    const double corrected=raw+error(raw);
    return corrected<minimum_?minimum_:(corrected>maximum_?maximum_:corrected);
}
}
