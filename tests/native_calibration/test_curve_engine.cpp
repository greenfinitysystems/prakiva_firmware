#include <cassert>
#include <cmath>
#include "core/prakiva_curve_engine.h"
#include "core/prakiva_calibration_curve.h"
using namespace prakiva;
int main() {
  CalibrationCurve c;
  assert(c.prepare(-20,20,nullptr,0));
  assert(std::abs(c.correct(8)-8)<1e-12);
  CalibrationPoint p[]={{3.8,4.0},{6.9,7.0}};
  assert(c.prepare(-20,20,p,2));
  assert(std::abs(c.correct(3.8)-4.0)<1e-10);
  assert(std::abs(c.correct(6.9)-7.0)<1e-10);
  assert(c.correct(-20)==-20 && c.correct(20)==20);
  assert(!c.prepare(-20,20,p,17));
  HermitePoint pts[]={{0,0},{1,1},{2,0}};double t[3];double v;
  assert(PrakivaCurveEngine::prepareTangents(pts,3,t));
  assert(PrakivaCurveEngine::evaluate(pts,t,3,1,v));
  assert(std::abs(v-1)<1e-12);
}
