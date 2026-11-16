#pragma once
#include <stddef.h>

namespace prakiva {
// Shared mathematical kernel for periodic actuator curves and bounded calibration.
// Callers construct their own domain and boundary points. No heap allocation.
struct HermitePoint { double x; double y; };
class PrakivaCurveEngine {
public:
    static bool prepareTangents(const HermitePoint *points, size_t count,
                                double *tangents);
    static double interpolate(double y0, double y1, double m0, double m1,
                              double width, double fraction);
    static bool evaluate(const HermitePoint *points, const double *tangents,
                         size_t count, double x, double &result);
};
}
