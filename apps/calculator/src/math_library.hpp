#ifndef PICOOS_CALCULATOR_MATH_LIBRARY_HPP
#define PICOOS_CALCULATOR_MATH_LIBRARY_HPP

// GCC's freestanding C++ headers intentionally exclude <cmath>. Call the C
// libm ABI supplied by the pinned Arm toolchain, without a hosted C++ runtime.
#if defined(__arm__)
extern "C" {
double sqrt(double);
double log(double);
double log10(double);
double exp(double);
double pow(double, double);
double sin(double);
double cos(double);
double tan(double);
double asin(double);
double acos(double);
double atan(double);
double atan2(double, double);
double sinh(double);
double cosh(double);
double tanh(double);
double floor(double);
double ceil(double);
double round(double);
double trunc(double);
double fmod(double, double);
double hypot(double, double);
double erfc(double);
double lgamma(double);
}
namespace picoos::calculator::math {
using ::acos;
using ::asin;
using ::atan;
using ::atan2;
using ::ceil;
using ::cos;
using ::cosh;
using ::erfc;
using ::exp;
using ::floor;
using ::fmod;
using ::hypot;
using ::lgamma;
using ::log;
using ::log10;
using ::pow;
using ::round;
using ::sin;
using ::sinh;
using ::sqrt;
using ::tan;
using ::tanh;
using ::trunc;
}  // namespace picoos::calculator::math
#else
#include <cmath>
namespace picoos::calculator {
namespace math = std;
}
#endif
#endif
