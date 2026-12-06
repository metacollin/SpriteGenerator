// detmath accuracy (against long double references) and the exact phase
// identities the animation code relies on; FeatureRng properties.
#include <cmath>
#include <cstring>
#include <random>

#include "check.hpp"
#include "spritegen/detmath.hpp"
#include "spritegen/rng.hpp"

using namespace spritegen;

namespace {

int64_t ordered(double x) {
    int64_t i;
    std::memcpy(&i, &x, 8);
    return i < 0 ? INT64_MIN - i : i;
}

// distance in ulps, with an absolute floor for results near zero
double ulps(double got, long double want, double abs_floor = 0) {
    const double w = static_cast<double>(want);
    if (std::fabs(got - w) <= abs_floor) return 0;
    return static_cast<double>(std::llabs(ordered(got) - ordered(w)));
}

constexpr long double kTauL = 6.283185307179586476925286766559005768L;

}  // namespace

TEST_SUITE(detmath) {
    std::mt19937_64 rng(42);
    std::uniform_real_distribution<double> turns(-4.0, 4.0), unit(-1.0, 1.0), pos(1e-6, 1e6);
    double worst_sin = 0, worst_atan = 0, worst_cbrt = 0, worst_log = 0, worst_exp = 0, worst_pow = 0;
    for (int i = 0; i < 1000000; ++i) {
        const double t = turns(rng);
        worst_sin = std::max(worst_sin, ulps(detmath::sin_turns(t), sinl(kTauL * t), 1e-16));
        worst_sin = std::max(worst_sin, ulps(detmath::cos_turns(t), cosl(kTauL * t), 1e-16));
        const double y = unit(rng) * 10, x = unit(rng) * 10;
        worst_atan = std::max(worst_atan, ulps(detmath::atan2_turns(y, x), atan2l(y, x) / kTauL, 1e-17));
        const double p = pos(rng);
        worst_cbrt = std::max(worst_cbrt, ulps(detmath::cbrt(p), cbrtl(p)));
        worst_cbrt = std::max(worst_cbrt, ulps(detmath::cbrt(-p), -cbrtl(p)));
        worst_log = std::max(worst_log, ulps(detmath::log2(p), log2l(p), 1e-16));
        const double e = unit(rng) * 60;
        worst_exp = std::max(worst_exp, ulps(detmath::exp2(e), exp2l(e)));
        const double b = std::fabs(unit(rng)) + 1e-9, ex = unit(rng) * 3;
        worst_pow = std::max(worst_pow, ulps(detmath::pow(b, ex), powl(b, ex)));
    }
    CHECK(worst_sin <= 2, "sin/cos_turns: %.0f ulp", worst_sin);
    CHECK(worst_atan <= 4, "atan2_turns: %.0f ulp", worst_atan);
    CHECK(worst_cbrt <= 2, "cbrt: %.0f ulp", worst_cbrt);
    CHECK(worst_log <= 2, "log2: %.0f ulp", worst_log);
    CHECK(worst_exp <= 2, "exp2: %.0f ulp", worst_exp);
    CHECK(worst_pow <= 64, "pow: %.0f ulp", worst_pow);  // error grows with |y log2 x|
    std::fprintf(stderr, "  max ulp: sin/cos %.0f, atan2 %.0f, cbrt %.0f, log2 %.0f, exp2 %.0f, pow %.0f\n",
                 worst_sin, worst_atan, worst_cbrt, worst_log, worst_exp, worst_pow);

    // special values
    CHECK(detmath::sin_turns(0) == 0 && detmath::cos_turns(0) == 1, "sin/cos at 0");
    CHECK(detmath::sin_turns(0.25) == 1 && detmath::sin_turns(0.5) == 0, "sin at quarter turns");
    CHECK(detmath::cbrt(27.0) == 3.0 && detmath::cbrt(-8.0) == -2.0, "cbrt exact cubes");
    CHECK(detmath::exp2(10) == 1024 && detmath::log2(1024) == 10, "exp2/log2 powers of two");
    CHECK(detmath::atan2_turns(1, 0) == 0.25 && detmath::atan2_turns(0, -1) == 0.5, "atan2 axes");
    CHECK(std::fabs(detmath::acos_turns(0) - 0.25) < 1e-16, "acos(0)");

    // exact rational phase identities
    int bad = 0;
    for (int64_t den = 1; den <= 300; ++den) {
        for (int64_t num = -2 * den; num <= 2 * den; ++num) {
            const double s = detmath::sin_ratio(num, den), c = detmath::cos_ratio(num, den);
            bad += detmath::sin_ratio(num + den, den) != s || detmath::cos_ratio(num + 3 * den, den) != c;
            bad += detmath::sin_ratio(num * 3, den * 3) != s || detmath::cos_ratio(num * 2, den * 2) != c;
            if (den % 2 == 0) {
                bad += detmath::sin_ratio(num + den / 2, den) != -s;
                bad += detmath::cos_ratio(num + den / 2, den) != -c;
            }
            bad += std::fabs(s - std::sin(kTauL * num / den)) > 4e-16;
        }
    }
    CHECK(bad == 0, "phase identities violated %d times", bad);
    CHECK(detmath::sin_ratio(1, 4) == 1 && detmath::cos_ratio(1, 2) == -1, "ratio quarter/half turns");

    // sincos_sym: exactly odd / even, accurate, exact quarter turns
    {
        std::mt19937_64 r2(7);
        std::uniform_real_distribution<double> wide(-3.0, 3.0), small(-1e-3, 1e-3);
        int asym = 0;
        double worst = 0;
        for (int i = 0; i < 1000000; ++i) {
            const double t = i % 8 == 0 ? small(r2) : wide(r2);
            if (t == 0) continue;
            double s, c, sn, cn;
            detmath::sincos_sym(t, s, c);
            detmath::sincos_sym(-t, sn, cn);
            const double ms = -s;
            asym += std::memcmp(&sn, &ms, sizeof sn) != 0 || std::memcmp(&cn, &c, sizeof c) != 0;
            worst = std::max(worst, ulps(s, sinl(kTauL * t), 1e-16));
            worst = std::max(worst, ulps(c, cosl(kTauL * t), 1e-16));
        }
        CHECK(asym == 0, "sincos_sym not exactly odd/even in %d cases", asym);
        CHECK(worst <= 2, "sincos_sym: %.0f ulp", worst);
        int quarter_bad = 0;
        for (int k = -8; k <= 8; ++k) {
            double s, c;
            detmath::sincos_sym(k * 0.25, s, c);
            const double es = (k % 2 == 0) ? 0.0 : ((((k % 4) + 4) % 4) == 1 ? 1.0 : -1.0);
            const double ec = (k % 2 != 0) ? 0.0 : (((k % 4) + 4) % 4 == 0 ? 1.0 : -1.0);
            quarter_bad += s != es || c != ec || (c == 0 && std::signbit(c)) || (k >= 0 && s == 0 && std::signbit(s));
        }
        CHECK(quarter_bad == 0, "sincos_sym quarter turns: %d wrong", quarter_bad);
    }
}

TEST_SUITE(feature_rng) {
    FeatureRng a(42, salt("eyes")), b(42, salt("eyes")), c(42, salt("body")), d(43, salt("eyes"));
    bool same = true, diff_salt = false, diff_seed = false;
    for (int i = 0; i < 100; ++i) {
        const uint64_t x = a.next(), y = b.next(), z = c.next(), w = d.next();
        same &= x == y;
        diff_salt |= x != z;
        diff_seed |= x != w;
    }
    CHECK(same && diff_salt && diff_seed, "FeatureRng determinism/independence");
    // forks are stable and independent of how much the parent was used
    FeatureRng p(7, salt("appendage"));
    const uint64_t f1 = p.fork(3).next();
    CHECK(FeatureRng(7, salt("appendage")).fork(3).next() == f1, "fork stable");
    CHECK(FeatureRng(7, salt("appendage")).fork(4).next() != f1, "fork keys independent");
    // uniform in [0,1), below in range, rough uniformity
    FeatureRng r(1, 2);
    int buckets[10] = {};
    bool range_ok = true;
    for (int i = 0; i < 100000; ++i) {
        const double u = r.uniform();
        range_ok &= u >= 0 && u < 1;
        ++buckets[static_cast<int>(u * 10)];
        const int k = r.below(7);
        range_ok &= k >= 0 && k < 7;
    }
    CHECK(range_ok, "FeatureRng ranges");
    for (int k : buckets) CHECK(k > 9500 && k < 10500, "FeatureRng uniformity bucket %d", k);
}
