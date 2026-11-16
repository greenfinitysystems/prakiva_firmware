#include "core/prakiva_curve_engine.h"
#include <math.h>

namespace prakiva {
double PrakivaCurveEngine::interpolate(double y0,double y1,double m0,double m1,double h,double t) {
    const double t2=t*t,t3=t2*t;
    return (2.0*t3-3.0*t2+1.0)*y0+(t3-2.0*t2+t)*h*m0+
           (-2.0*t3+3.0*t2)*y1+(t3-t2)*h*m1;
}
bool PrakivaCurveEngine::prepareTangents(const HermitePoint *p,size_t n,double *t) {
    if (!p || !t || n<2) return false;
    // Fixed maximum bounds the stack and mirrors the scheduler's original capacity.
    if (n>198) return false;
    double s[198]={};
    for(size_t i=0;i+1<n;++i) {
        const double dx=p[i+1].x-p[i].x;
        if(!(dx>0.0) || !isfinite(dx) || !isfinite(p[i].y) || !isfinite(p[i+1].y)) return false;
        s[i]=(p[i+1].y-p[i].y)/dx;
        if(!isfinite(s[i])) return false;
    }
    t[0]=s[0]; t[n-1]=s[n-2];
    for(size_t i=1;i+1<n;++i) {
        const double before=s[i-1],after=s[i];
        t[i]=(before==0.0 || after==0.0 || ((before<0.0)!=(after<0.0)))?0.0:(before+after)/2.0;
    }
    for(size_t i=0;i+1<n;++i) {
        if(s[i]==0.0) {t[i]=t[i+1]=0.0;}
        else {
            const double a=t[i]/s[i],b=t[i+1]/s[i],norm=a*a+b*b;
            if(norm>9.0) {
                const double tau=3.0/sqrt(norm);
                t[i]=tau*a*s[i];t[i+1]=tau*b*s[i];
            }
        }
    }
    return true;
}
bool PrakivaCurveEngine::evaluate(const HermitePoint *p,const double *t,size_t n,double x,double &result) {
    if(!p || !t || n<2 || !isfinite(x)) return false;
    for(size_t i=0;i+1<n;++i) {
        if(x<p[i].x || x>p[i+1].x) continue;
        const double h=p[i+1].x-p[i].x;
        if(!(h>0.0)) return false;
        result=interpolate(p[i].y,p[i+1].y,t[i],t[i+1],h,(x-p[i].x)/h);
        return isfinite(result);
    }
    return false;
}
}
