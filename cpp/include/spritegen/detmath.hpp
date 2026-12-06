// Deterministic math for the new features.
//
// These functions use only IEEE-754 basic operations (+ - * / sqrt, floor,
// frexp, ldexp), evaluated in a fixed order, so they return the same bits on
// every platform and compiler (with -ffp-contract=off). libm results differ
// between implementations, which would make golden tests non-portable. The
// classic pipeline keeps using std:: functions (Godot parity).
//
// Angles are in turns (1 turn = 360 degrees) unless noted.
#pragma once

#include <cstdint>

namespace spritegen::detmath {

double sin_turns(double t);  // sin(2*pi*t)
double cos_turns(double t);  // cos(2*pi*t)

// sin and cos of t turns from one argument reduction of |t|, so they are
// exactly odd / even: sincos_sym(-t) gives (-s, c) bit for bit (t != 0).
// Quarter turns are exact (+0.0, never -0.0, for zeros). Rotations built from
// these pairs mirror exactly: conjugate angles give conjugate products.
void sincos_sym(double t, double& s, double& c);

// sin / cos of the exact rational phase num/den turns (den > 0). Identities
// hold bit-exactly: phase(num + den) == phase(num), phase(num + den/2) ==
// -phase(num) for even den, and phase(m*num, m*den) == phase(num, den).
double sin_ratio(int64_t num, int64_t den);
double cos_ratio(int64_t num, int64_t den);

double atan2_turns(double y, double x);  // in (-1/2, 1/2]
double acos_turns(double x);             // in [0, 1/2], x clamped to [-1, 1]

double cbrt(double x);
double log2(double x);  // x > 0
double exp2(double x);
double pow(double x, double y);  // x >= 0

double srgb_to_linear(double c);
double linear_to_srgb(double c);

constexpr double kPi = 3.141592653589793238462643383279502884;
constexpr double kTau = 6.283185307179586476925286766559005768;

inline double smoothstep(double e0, double e1, double x) {
    double t = (x - e0) / (e1 - e0);
    t = t < 0 ? 0 : (t > 1 ? 1 : t);
    return t * t * (3 - 2 * t);
}

}  // namespace spritegen::detmath
