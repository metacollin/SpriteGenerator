#include "spritegen/detmath.hpp"

#include <cmath>

namespace spritegen::detmath {

namespace {

// Polynomial coefficients computed with 60-digit arithmetic (see the plan /
// commit message); the compiler rounds each literal correctly.
constexpr double kSin[] = {
    6.2831853071795864769252868e+0,  -4.1341702240399760233968420e+1, 8.1605249276075054203397683e+1,
    -7.6705859753061385841630641e+1, 4.2058693944897653144986811e+1,  -1.5094642576822990391826616e+1,
    3.8199525848482821277337921e+0,  -7.1812230177850051223174028e-1, 1.0422916220813984117271045e-1,
    -1.2031585942120627233202568e-2};
constexpr double kCos[] = {
    1.0000000000000000000000000e+0,  -1.9739208802178717237668982e+1, 6.4939394022668291490960222e+1,
    -8.5456817206693727736019506e+1, 6.0244641371876660362721114e+1,  -2.6426256783374397452900653e+1,
    7.9035363713184688042121034e+0,  -1.7143907110886720654215861e+0, 2.8200596845579121507027017e-1,
    -3.6382841142545670771751223e-2};
constexpr double kAtan[] = {
    1.5915494309189533576888376e-1,  -5.3051647697298445256294588e-2, 3.1830988618379067153776753e-2,
    -2.2736420441699333681269109e-2, 1.7683882565766148418764863e-2,  -1.4468631190172303251716706e-2,
    1.2242687930145795059144905e-2,  -1.0610329539459689051258918e-2, 9.3620554759938432805225743e-3,
    -8.3765759522050176720465139e-3, 7.5788068138997778937563697e-3,  -6.9197801344302319899514680e-3,
    6.3661977236758134307553505e-3,  -5.8946275219220494729216209e-3, 5.4881014859274253713408194e-3,
    -5.1340304223192043796414117e-3};
constexpr double kLog2[] = {
    2.8853900817779268147198494e+0, 9.6179669392597560490661645e-1, 5.7707801635558536294396987e-1,
    4.1219858311113240210283562e-1, 3.2059889797532520163553882e-1, 2.6230818925253880133816812e-1,
    2.2195308321368667805537303e-1, 1.9235933878519512098132329e-1, 1.6972882833987804792469702e-1,
    1.5186263588304877972209733e-1, 1.3739952770371080070094521e-1, 1.2545174268599681803129780e-1,
    1.1541560327111707258879397e-1};
constexpr double kExp2[] = {
    1.0000000000000000000000000e+0,  6.9314718055994530941723212e-1,  2.4022650695910071233355126e-1,
    5.5504108664821579953142264e-2,  9.6181291076284771619790716e-3,  1.3333558146428443423412222e-3,
    1.5403530393381609954437097e-4,  1.5252733804059840280025439e-5,  1.3215486790144309488403758e-6,
    1.0178086009239699727490008e-7,  7.0549116208011233298753922e-9,  4.4455382718708114975964086e-10,
    2.5678435993488205141994802e-11, 1.3691488853904128880891954e-12, 6.7787263548225456334491043e-14,
    3.1324367070884286216349444e-15, 1.3570247948755147193112966e-16, 5.5330465324582420434855461e-18};
constexpr double kSqrt3 = 1.7320508075688772935274463e+0;
constexpr double kTwoMinusSqrt3 = 2.6794919243112270647255366e-1;

template <std::size_t N>
double horner(const double (&c)[N], double x) {
    double r = c[N - 1];
    for (std::size_t i = N - 1; i-- > 0;) r = r * x + c[i];
    return r;
}

inline double sin_small(double r) { return r * horner(kSin, r * r); }  // |r| <= 1/8
inline double cos_small(double r) { return horner(kCos, r * r); }

// sin(2*pi*(q/4 + r)) for quadrant q (any integer) and |r| <= 1/8.
inline double sin_quadrant(int64_t q, double r) {
    switch (static_cast<int>(q & 3)) {
        case 0: return sin_small(r);
        case 1: return cos_small(r);
        case 2: return -sin_small(r);
        default: return -cos_small(r);
    }
}

// atan(t)/(2*pi) for 0 <= t <= 1
double atan_unit_turns(double t) {
    if (t > kTwoMinusSqrt3) {
        // atan(t) = pi/6 + atan((sqrt3*t - 1) / (sqrt3 + t))
        const double u = (kSqrt3 * t - 1.0) / (kSqrt3 + t);
        return 1.0 / 12.0 + u * horner(kAtan, u * u);
    }
    return t * horner(kAtan, t * t);
}

}  // namespace

double sin_turns(double t) {
    const double f = t - std::floor(t);              // [0, 1), exact
    const double q = std::floor(f * 4.0 + 0.5);      // nearest quarter
    const double r = f - q * 0.25;                   // exact (Sterbenz)
    return sin_quadrant(static_cast<int64_t>(q), r);
}

double cos_turns(double t) { return sin_turns(t + 0.25); }

void sincos_sym(double t, double& s, double& c) {
    const double a = std::fabs(t);
    const double f = a - std::floor(a);          // [0, 1), exact
    const double q = std::floor(f * 4.0 + 0.5);  // nearest quarter
    const double r = f - q * 0.25;               // exact (Sterbenz)
    const int64_t qi = static_cast<int64_t>(q);
    // cos(x) = sin(x + quarter): the same remainder one quadrant on; "+ 0.0"
    // turns -0.0 into +0.0
    const double sv = sin_quadrant(qi, r) + 0.0;
    c = sin_quadrant(qi + 1, r) + 0.0;
    s = t < 0 ? -sv : sv;
}

double sin_ratio(int64_t num, int64_t den) {
    num %= den;
    if (num < 0) num += den;
    // q = round(4*num/den) in integers; r = (4*num - q*den) / (4*den) exactly
    const int64_t q = (8 * num + den) / (2 * den);
    const int64_t rn = 4 * num - q * den;
    return sin_quadrant(q, static_cast<double>(rn) / static_cast<double>(4 * den));
}

double cos_ratio(int64_t num, int64_t den) {
    // cos(x) = sin(x + 1/4 turn) = sin((4*num + den) / (4*den))
    num %= den;
    if (num < 0) num += den;
    return sin_ratio(4 * num + den, 4 * den);
}

double atan2_turns(double y, double x) {
    if (x == 0 && y == 0) return 0;
    const double ax = std::fabs(x), ay = std::fabs(y);
    double a = ay <= ax ? atan_unit_turns(ay / ax) : 0.25 - atan_unit_turns(ax / ay);
    if (x < 0) a = 0.5 - a;
    return y < 0 ? -a : a;
}

double acos_turns(double x) {
    if (x >= 1) return 0;
    if (x <= -1) return 0.5;
    return atan2_turns(std::sqrt((1 - x) * (1 + x)), x);
}

double cbrt(double x) {
    if (x == 0 || !std::isfinite(x)) return x;
    int e;
    double m = std::frexp(std::fabs(x), &e);  // [0.5, 1)
    int r = e % 3;
    if (r < 0) r += 3;
    const int q = (e - r) / 3;
    m = std::ldexp(m, r);  // [0.5, 4)
    double y = 0.62 + 0.29 * m;
    for (int i = 0; i < 6; ++i) y = y - (y * y * y - m) / (3.0 * y * y);
    const double out = std::ldexp(y, q);
    return x < 0 ? -out : out;
}

double log2(double x) {
    int e;
    double m = std::frexp(x, &e);  // [0.5, 1)
    if (m < 0.70710678118654752440) {
        m *= 2;
        e -= 1;
    }
    const double z = (m - 1) / (m + 1);
    return e + z * horner(kLog2, z * z);
}

double exp2(double x) {
    if (x > 1023) return INFINITY;
    if (x < -1074) return 0;
    const double n = std::floor(x + 0.5);
    const double f = x - n;  // [-0.5, 0.5]
    return std::ldexp(horner(kExp2, f), static_cast<int>(n));
}

double pow(double x, double y) {
    if (x <= 0) return 0;
    if (y == 0) return 1;
    return exp2(y * log2(x));
}

double srgb_to_linear(double c) {
    return c <= 0.04045 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4);
}

double linear_to_srgb(double c) {
    return c <= 0.0031308 ? 12.92 * c : 1.055 * pow(c, 1.0 / 2.4) - 0.055;
}

}  // namespace spritegen::detmath
