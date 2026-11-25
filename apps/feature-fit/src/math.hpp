#pragma once
// Same pinned toolchain libm as Calculator; no hosted C++ runtime on RP2350.
#if defined(__STDC_HOSTED__) && __STDC_HOSTED__ == 0
extern "C" {
double sqrt(double);
double sin(double);
double cos(double);
double atan2(double, double);
double asin(double);
double hypot(double, double);
double log(double);
double log10(double);
double pow(double, double);
double floor(double);
}
namespace feature::math {
using ::asin;
using ::atan2;
using ::cos;
using ::floor;
using ::hypot;
using ::log;
using ::log10;
using ::pow;
using ::sin;
using ::sqrt;
inline bool isfinite(double v) { return __builtin_isfinite(v); }
template <class T> constexpr T abs(T v) { return v < 0 ? -v : v; }
} // namespace feature::math
#else
#include <cmath>
namespace feature {
namespace math = std;
}
#endif
