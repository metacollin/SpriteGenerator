#include "spritegen/noise.hpp"

#include <algorithm>

#if defined(__AVX512F__) && defined(__AVX512VL__)
#include <immintrin.h>
#define SPRITEGEN_OSN_AVX512 1
#else
#define SPRITEGEN_OSN_AVX512 0
#endif

namespace spritegen {

namespace {

constexpr double kStretch2D = -0.211324865405187;  // (1/sqrt(2+1)-1)/2
constexpr double kSquish2D = 0.366025403784439;    // (sqrt(2+1)-1)/2
constexpr double kNorm2D = 47.0;

// gradients2D[] = { 5,2, 2,5, -5,2, -2,5, 5,-2, 2,-5, -5,-2, -2,-5 }
constexpr int8_t kGrad2D[16] = {5, 2, 2, 5, -5, 2, -2, 5, 5, -2, 2, -5, -5, -2, -2, -5};

inline int fast_floor(double x) {
    const int xi = static_cast<int>(x);
    return x < xi ? xi - 1 : xi;
}

inline double extrapolate2(const OsnContext& ctx, int xsb, int ysb, double dx, double dy) {
    const int32_t* perm = ctx.perm;
    const int index = perm[(perm[xsb & 0xFF] + ysb) & 0xFF] & 0x0E;
    return kGrad2D[index] * dx + kGrad2D[index + 1] * dy;
}

}  // namespace

namespace {

// x mod d for 64-bit x and small d without a hardware divide (Lemire et al.,
// "Faster remainder by direct computation"); exact for every x.
struct FastMod {
    unsigned __int128 m[257];
    uint64_t two64[257];  // 2^64 mod d
    FastMod() {
        for (uint64_t d = 1; d <= 256; ++d) {
            m[d] = ~static_cast<unsigned __int128>(0) / d + 1;
            two64[d] = (~uint64_t{0} % d + 1) % d;
        }
    }
    static uint64_t mul_hi(unsigned __int128 low, uint64_t d) {
        unsigned __int128 bottom = static_cast<uint64_t>(low) * static_cast<unsigned __int128>(d);
        bottom >>= 64;
        const unsigned __int128 top = (low >> 64) * d;
        return static_cast<uint64_t>((bottom + top) >> 64);
    }
    uint64_t mod(uint64_t x, uint64_t d) const { return mul_hi(m[d] * x, d); }
};

const FastMod& fast_mod() {
    static const FastMod f;
    return f;
}

}  // namespace

void OsnContext::init(int64_t seed_in) {
    // The reference code runs this LCG in signed 64-bit arithmetic (wrapping
    // in practice) and takes r = (seed + 31) % (i + 1), adding i + 1 when r is
    // negative, i.e. the euclidean remainder of the signed value. Unsigned
    // arithmetic gives the same bits; a negative value s equals u - 2^64, so
    // its remainder is (u mod d - 2^64 mod d) mod d.
    const FastMod& fm = fast_mod();
    int16_t source[256];
    for (int i = 0; i < 256; ++i) source[i] = static_cast<int16_t>(i);
    uint64_t seed = static_cast<uint64_t>(seed_in);
    constexpr uint64_t kMul = 6364136223846793005ULL;
    constexpr uint64_t kAdd = 1442695040888963407ULL;
    seed = seed * kMul + kAdd;
    seed = seed * kMul + kAdd;
    seed = seed * kMul + kAdd;
    for (int i = 255; i >= 0; --i) {
        seed = seed * kMul + kAdd;
        const uint64_t u = seed + 31;
        const uint64_t d = static_cast<uint64_t>(i + 1);
        uint64_t r = fm.mod(u, d);
        // negative: r - (2^64 mod d), wrapped into [0, d)
        const uint64_t t = static_cast<int64_t>(u) < 0 ? fm.two64[d] : 0;
        r = r >= t ? r - t : r + d - t;
        perm[i] = source[r];
        source[r] = source[i];
    }
}

void OsnContext::init_reference(int64_t seed_in) {
    int16_t source[256];
    for (int i = 0; i < 256; ++i) source[i] = static_cast<int16_t>(i);
    uint64_t seed = static_cast<uint64_t>(seed_in);
    constexpr uint64_t kMul = 6364136223846793005ULL;
    constexpr uint64_t kAdd = 1442695040888963407ULL;
    seed = seed * kMul + kAdd;
    seed = seed * kMul + kAdd;
    seed = seed * kMul + kAdd;
    for (int i = 255; i >= 0; --i) {
        seed = seed * kMul + kAdd;
        int r = static_cast<int>((static_cast<int64_t>(seed + 31)) % (i + 1));
        if (r < 0) r += i + 1;
        perm[i] = source[r];
        source[r] = source[i];
    }
}

double osn_noise2(const OsnContext& ctx, double x, double y) {
    // Place input coordinates onto grid.
    const double stretchOffset = (x + y) * kStretch2D;
    const double xs = x + stretchOffset;
    const double ys = y + stretchOffset;

    // Floor to get grid coordinates of rhombus (stretched square) super-cell origin.
    int xsb = fast_floor(xs);
    int ysb = fast_floor(ys);

    // Skew out to get actual coordinates of rhombus origin.
    const double squishOffset = (xsb + ysb) * kSquish2D;
    const double xb = xsb + squishOffset;
    const double yb = ysb + squishOffset;

    // Grid coordinates relative to rhombus origin.
    const double xins = xs - xsb;
    const double yins = ys - ysb;
    const double inSum = xins + yins;

    // Positions relative to origin point.
    double dx0 = x - xb;
    double dy0 = y - yb;

    double dx_ext, dy_ext;
    int xsv_ext, ysv_ext;
    double value = 0;

    // Contribution (1,0)
    const double dx1 = dx0 - 1 - kSquish2D;
    const double dy1 = dy0 - 0 - kSquish2D;
    double attn1 = 2 - dx1 * dx1 - dy1 * dy1;
    if (attn1 > 0) {
        attn1 *= attn1;
        value += attn1 * attn1 * extrapolate2(ctx, xsb + 1, ysb + 0, dx1, dy1);
    }

    // Contribution (0,1)
    const double dx2 = dx0 - 0 - kSquish2D;
    const double dy2 = dy0 - 1 - kSquish2D;
    double attn2 = 2 - dx2 * dx2 - dy2 * dy2;
    if (attn2 > 0) {
        attn2 *= attn2;
        value += attn2 * attn2 * extrapolate2(ctx, xsb + 0, ysb + 1, dx2, dy2);
    }

    if (inSum <= 1) {  // inside the triangle (2-simplex) at (0,0)
        const double zins = 1 - inSum;
        if (zins > xins || zins > yins) {
            if (xins > yins) {
                xsv_ext = xsb + 1;
                ysv_ext = ysb - 1;
                dx_ext = dx0 - 1;
                dy_ext = dy0 + 1;
            } else {
                xsv_ext = xsb - 1;
                ysv_ext = ysb + 1;
                dx_ext = dx0 + 1;
                dy_ext = dy0 - 1;
            }
        } else {
            xsv_ext = xsb + 1;
            ysv_ext = ysb + 1;
            dx_ext = dx0 - 1 - 2 * kSquish2D;
            dy_ext = dy0 - 1 - 2 * kSquish2D;
        }
    } else {  // inside the triangle (2-simplex) at (1,1)
        const double zins = 2 - inSum;
        if (zins < xins || zins < yins) {
            if (xins > yins) {
                xsv_ext = xsb + 2;
                ysv_ext = ysb + 0;
                dx_ext = dx0 - 2 - 2 * kSquish2D;
                dy_ext = dy0 + 0 - 2 * kSquish2D;
            } else {
                xsv_ext = xsb + 0;
                ysv_ext = ysb + 2;
                dx_ext = dx0 + 0 - 2 * kSquish2D;
                dy_ext = dy0 - 2 - 2 * kSquish2D;
            }
        } else {
            dx_ext = dx0;
            dy_ext = dy0;
            xsv_ext = xsb;
            ysv_ext = ysb;
        }
        xsb += 1;
        ysb += 1;
        dx0 = dx0 - 1 - 2 * kSquish2D;
        dy0 = dy0 - 1 - 2 * kSquish2D;
    }

    // Contribution (0,0) or (1,1)
    double attn0 = 2 - dx0 * dx0 - dy0 * dy0;
    if (attn0 > 0) {
        attn0 *= attn0;
        value += attn0 * attn0 * extrapolate2(ctx, xsb, ysb, dx0, dy0);
    }

    // Extra vertex
    double attn_ext = 2 - dx_ext * dx_ext - dy_ext * dy_ext;
    if (attn_ext > 0) {
        attn_ext *= attn_ext;
        value += attn_ext * attn_ext * extrapolate2(ctx, xsv_ext, ysv_ext, dx_ext, dy_ext);
    }

    return value / kNorm2D;
}

void osn_noise2_batch_scalar(const OsnContext& ctx, const double* x, const double* y, double* out,
                             std::size_t n) {
    for (std::size_t i = 0; i < n; ++i) out[i] = osn_noise2(ctx, x[i], y[i]);
}

#if SPRITEGEN_OSN_AVX512

namespace {

struct Simd {
    __m512d squish, two_squish, one, two, zero;
    __m512d gx, gy;  // gradient table split into x / y components, 8 entries each
    __m256i mask_ff, mask_0e, i1, i2;
    __m512i ptab[4];  // the permutation table as 256 bytes (set per context)

    Simd() {
        squish = _mm512_set1_pd(kSquish2D);
        two_squish = _mm512_set1_pd(2 * kSquish2D);
        one = _mm512_set1_pd(1.0);
        two = _mm512_set1_pd(2.0);
        zero = _mm512_setzero_pd();
        alignas(64) double tx[8], ty[8];
        for (int i = 0; i < 8; ++i) {
            tx[i] = kGrad2D[2 * i];
            ty[i] = kGrad2D[2 * i + 1];
        }
        gx = _mm512_load_pd(tx);
        gy = _mm512_load_pd(ty);
        for (__m512i& t : ptab) t = _mm512_setzero_si512();
        mask_ff = _mm256_set1_epi32(0xFF);
        mask_0e = _mm256_set1_epi32(0x0E);
        i1 = _mm256_set1_epi32(1);
        i2 = _mm256_set1_epi32(2);
    }
};

// perm[i & 0xFF] for 8 int32 lanes.
inline __m256i perm_lookup(const Simd& k, const int32_t* perm, __m256i i) {
    i = _mm256_and_si256(i, k.mask_ff);
#if defined(__AVX512VBMI__)
    // The 256-entry byte table lives in four zmm registers; two 128-byte
    // vpermi2b lookups plus a blend on bit 7 replace a slow vpgatherdd.
    // Lanes are int32 whose upper three bytes index table[0]: mask them off.
    (void)perm;
    const __m512i idx = _mm512_castsi256_si512(i);
    const __m512i lo = _mm512_permutex2var_epi8(k.ptab[0], idx, k.ptab[1]);
    const __m512i hi = _mm512_permutex2var_epi8(k.ptab[2], idx, k.ptab[3]);
    const __mmask64 upper = _mm512_test_epi8_mask(idx, _mm512_set1_epi8(static_cast<char>(0x80)));
    const __m512i r = _mm512_mask_blend_epi8(upper, lo, hi);
    return _mm256_and_si256(_mm512_castsi512_si256(r), k.mask_ff);
#else
    return _mm256_i32gather_epi32(perm, i, 4);
#endif
}

// gradients2D[index] * dx + gradients2D[index + 1] * dy, 8 lanes.
inline __m512d extrapolate2_x8(const Simd& k, const int32_t* perm, __m256i xsb, __m256i ysb,
                               __m512d dx, __m512d dy) {
    const __m256i p0 = perm_lookup(k, perm, xsb);
    const __m256i p1 = perm_lookup(k, perm, _mm256_add_epi32(p0, ysb));
    // index is even in [0, 14]; index/2 selects the gradient pair.
    const __m256i gi = _mm256_srli_epi32(_mm256_and_si256(p1, k.mask_0e), 1);
    const __m512i gi64 = _mm512_cvtepi32_epi64(gi);
    const __m512d gxv = _mm512_permutexvar_pd(gi64, k.gx);
    const __m512d gyv = _mm512_permutexvar_pd(gi64, k.gy);
    return _mm512_add_pd(_mm512_mul_pd(gxv, dx), _mm512_mul_pd(gyv, dy));
}

// value += attn^4 * extrapolate where attn = 2 - dx^2 - dy^2 > 0
inline __m512d contribution(const Simd& k, const int32_t* perm, __m512d value, __m256i xsb,
                            __m256i ysb, __m512d dx, __m512d dy) {
    __m512d attn = _mm512_sub_pd(_mm512_sub_pd(k.two, _mm512_mul_pd(dx, dx)), _mm512_mul_pd(dy, dy));
    const __mmask8 m = _mm512_cmp_pd_mask(attn, k.zero, _CMP_GT_OQ);
    attn = _mm512_mul_pd(attn, attn);
    const __m512d ext = extrapolate2_x8(k, perm, xsb, ysb, dx, dy);
    const __m512d term = _mm512_mul_pd(_mm512_mul_pd(attn, attn), ext);
    return _mm512_mask_add_pd(value, m, value, term);
}

void osn_noise2_x8(const Simd& k, const OsnContext& ctx, const double* px, const double* py,
                   double* out) {
    const int32_t* perm = ctx.perm;
    const __m512d x = _mm512_loadu_pd(px);
    const __m512d y = _mm512_loadu_pd(py);

    const __m512d stretchOffset = _mm512_mul_pd(_mm512_add_pd(x, y), _mm512_set1_pd(kStretch2D));
    const __m512d xs = _mm512_add_pd(x, stretchOffset);
    const __m512d ys = _mm512_add_pd(y, stretchOffset);

    // floor (identical to fastFloor for the coordinate range in use)
    // (+0.0 turns a -0.0 floor into +0.0, like the int round trip in fastFloor)
    const __m512d xsbf = _mm512_add_pd(
        _mm512_roundscale_pd(xs, _MM_FROUND_TO_NEG_INF | _MM_FROUND_NO_EXC), k.zero);
    const __m512d ysbf = _mm512_add_pd(
        _mm512_roundscale_pd(ys, _MM_FROUND_TO_NEG_INF | _MM_FROUND_NO_EXC), k.zero);
    __m256i xsb = _mm512_cvttpd_epi32(xsbf);
    __m256i ysb = _mm512_cvttpd_epi32(ysbf);

    // (xsb + ysb) is an exact int sum; converting the sum equals adding the doubles.
    const __m512d squishOffset = _mm512_mul_pd(_mm512_add_pd(xsbf, ysbf), k.squish);
    const __m512d xb = _mm512_add_pd(xsbf, squishOffset);
    const __m512d yb = _mm512_add_pd(ysbf, squishOffset);

    const __m512d xins = _mm512_sub_pd(xs, xsbf);
    const __m512d yins = _mm512_sub_pd(ys, ysbf);
    const __m512d inSum = _mm512_add_pd(xins, yins);

    __m512d dx0 = _mm512_sub_pd(x, xb);
    __m512d dy0 = _mm512_sub_pd(y, yb);

    __m512d value = k.zero;

    // Contribution (1,0)
    {
        const __m512d dx1 = _mm512_sub_pd(_mm512_sub_pd(dx0, k.one), k.squish);
        const __m512d dy1 = _mm512_sub_pd(dy0, k.squish);
        value = contribution(k, perm, value, _mm256_add_epi32(xsb, k.i1), ysb, dx1, dy1);
    }
    // Contribution (0,1)
    {
        const __m512d dx2 = _mm512_sub_pd(dx0, k.squish);
        const __m512d dy2 = _mm512_sub_pd(_mm512_sub_pd(dy0, k.one), k.squish);
        value = contribution(k, perm, value, xsb, _mm256_add_epi32(ysb, k.i1), dx2, dy2);
    }

    // Region selection. Compute every candidate and blend by mask.
    const __mmask8 lo = _mm512_cmp_pd_mask(inSum, k.one, _CMP_LE_OQ);
    const __mmask8 hi = static_cast<__mmask8>(~lo);
    const __m512d zlo = _mm512_sub_pd(k.one, inSum);
    const __m512d zhi = _mm512_sub_pd(k.two, inSum);
    const __mmask8 xgy = _mm512_cmp_pd_mask(xins, yins, _CMP_GT_OQ);
    const __mmask8 near_lo = _mm512_cmp_pd_mask(zlo, xins, _CMP_GT_OQ) |
                             _mm512_cmp_pd_mask(zlo, yins, _CMP_GT_OQ);
    const __mmask8 near_hi = _mm512_cmp_pd_mask(zhi, xins, _CMP_LT_OQ) |
                             _mm512_cmp_pd_mask(zhi, yins, _CMP_LT_OQ);

    const __m512d dx0m1 = _mm512_sub_pd(dx0, k.one);
    const __m512d dy0m1 = _mm512_sub_pd(dy0, k.one);
    const __m512d dx0m1m2s = _mm512_sub_pd(dx0m1, k.two_squish);  // dx0 - 1 - 2S
    const __m512d dy0m1m2s = _mm512_sub_pd(dy0m1, k.two_squish);

    // Default: hi && !near_hi  ->  (xsb, ysb, dx0, dy0)
    __m256i xe = xsb, ye = ysb;
    __m512d dxe = dx0, dye = dy0;

    // lo && !near_lo -> (xsb+1, ysb+1, dx0-1-2S, dy0-1-2S)
    {
        const __mmask8 m = lo & static_cast<__mmask8>(~near_lo);
        xe = _mm256_mask_blend_epi32(m, xe, _mm256_add_epi32(xsb, k.i1));
        ye = _mm256_mask_blend_epi32(m, ye, _mm256_add_epi32(ysb, k.i1));
        dxe = _mm512_mask_blend_pd(m, dxe, dx0m1m2s);
        dye = _mm512_mask_blend_pd(m, dye, dy0m1m2s);
    }
    // lo && near_lo && xins > yins -> (xsb+1, ysb-1, dx0-1, dy0+1)
    {
        const __mmask8 m = lo & near_lo & xgy;
        xe = _mm256_mask_blend_epi32(m, xe, _mm256_add_epi32(xsb, k.i1));
        ye = _mm256_mask_blend_epi32(m, ye, _mm256_sub_epi32(ysb, k.i1));
        dxe = _mm512_mask_blend_pd(m, dxe, dx0m1);
        dye = _mm512_mask_blend_pd(m, dye, _mm512_add_pd(dy0, k.one));
    }
    // lo && near_lo && !(xins > yins) -> (xsb-1, ysb+1, dx0+1, dy0-1)
    {
        const __mmask8 m = lo & near_lo & static_cast<__mmask8>(~xgy);
        xe = _mm256_mask_blend_epi32(m, xe, _mm256_sub_epi32(xsb, k.i1));
        ye = _mm256_mask_blend_epi32(m, ye, _mm256_add_epi32(ysb, k.i1));
        dxe = _mm512_mask_blend_pd(m, dxe, _mm512_add_pd(dx0, k.one));
        dye = _mm512_mask_blend_pd(m, dye, dy0m1);
    }
    // hi && near_hi && xins > yins -> (xsb+2, ysb, dx0-2-2S, dy0+0-2S)
    {
        const __mmask8 m = hi & near_hi & xgy;
        xe = _mm256_mask_blend_epi32(m, xe, _mm256_add_epi32(xsb, k.i2));
        dxe = _mm512_mask_blend_pd(m, dxe, _mm512_sub_pd(_mm512_sub_pd(dx0, k.two), k.two_squish));
        dye = _mm512_mask_blend_pd(m, dye, _mm512_sub_pd(_mm512_add_pd(dy0, k.zero), k.two_squish));
    }
    // hi && near_hi && !(xins > yins) -> (xsb, ysb+2, dx0+0-2S, dy0-2-2S)
    {
        const __mmask8 m = hi & near_hi & static_cast<__mmask8>(~xgy);
        ye = _mm256_mask_blend_epi32(m, ye, _mm256_add_epi32(ysb, k.i2));
        dxe = _mm512_mask_blend_pd(m, dxe, _mm512_sub_pd(_mm512_add_pd(dx0, k.zero), k.two_squish));
        dye = _mm512_mask_blend_pd(m, dye, _mm512_sub_pd(_mm512_sub_pd(dy0, k.two), k.two_squish));
    }
    // hi: origin moves to (1,1)
    xsb = _mm256_mask_blend_epi32(hi, xsb, _mm256_add_epi32(xsb, k.i1));
    ysb = _mm256_mask_blend_epi32(hi, ysb, _mm256_add_epi32(ysb, k.i1));
    dx0 = _mm512_mask_blend_pd(hi, dx0, dx0m1m2s);
    dy0 = _mm512_mask_blend_pd(hi, dy0, dy0m1m2s);

    // Contribution (0,0) or (1,1), then the extra vertex.
    value = contribution(k, perm, value, xsb, ysb, dx0, dy0);
    value = contribution(k, perm, value, xe, ye, dxe, dye);

    _mm512_storeu_pd(out, _mm512_div_pd(value, _mm512_set1_pd(kNorm2D)));
}

}  // namespace

void osn_noise2_batch(const OsnContext& ctx, const double* x, const double* y, double* out,
                      std::size_t n) {
    static const Simd base;
    Simd k = base;
#if defined(__AVX512VBMI__)
    alignas(64) uint8_t bytes[256];
    for (int j = 0; j < 256; ++j) bytes[j] = static_cast<uint8_t>(ctx.perm[j]);
    for (int j = 0; j < 4; ++j) k.ptab[j] = _mm512_load_si512(bytes + 64 * j);
#endif
    std::size_t i = 0;
    for (; i + 8 <= n; i += 8) osn_noise2_x8(k, ctx, x + i, y + i, out + i);
    if (i < n) {
        // pad the tail into a full vector
        alignas(64) double tx[8] = {}, ty[8] = {}, to[8];
        const std::size_t rem = n - i;
        std::copy_n(x + i, rem, tx);
        std::copy_n(y + i, rem, ty);
        osn_noise2_x8(k, ctx, tx, ty, to);
        std::copy_n(to, rem, out + i);
    }
}

bool osn_simd_enabled() { return true; }

#else

void osn_noise2_batch(const OsnContext& ctx, const double* x, const double* y, double* out,
                      std::size_t n) {
    osn_noise2_batch_scalar(ctx, x, y, out, n);
}

bool osn_simd_enabled() { return false; }

#endif

// ---------------------------------------------------------------------------

void OpenSimplexNoise::set_seed(int32_t seed) {
    seed_ = seed;
    initialized_ = 0;
    ensure_contexts();
}

void OpenSimplexNoise::ensure_contexts() {
    const int need = std::clamp(octaves, 1, kMaxOctaves);
    // Godot: open_simplex_noise(seed + i * 2, &contexts[i]) with int arithmetic.
    for (; initialized_ < need; ++initialized_) {
        const int32_t s = static_cast<int32_t>(static_cast<uint32_t>(seed_) +
                                               static_cast<uint32_t>(initialized_) * 2u);
        ctx_[initialized_].init(static_cast<int64_t>(s));
    }
}

float OpenSimplexNoise::get_noise_2d(float x, float y) {
    ensure_contexts();
    x /= period;
    y /= period;
    float amp = 1.0f;
    float max = 1.0f;
    float sum = static_cast<float>(osn_noise2(ctx_[0], x, y));
    int i = 0;
    const int oct = std::clamp(octaves, 1, kMaxOctaves);
    while (++i < oct) {
        x *= lacunarity;
        y *= lacunarity;
        amp *= persistence;
        max += amp;
        const double o = osn_noise2(ctx_[i], x, y);
        if (octave_in_double)
            sum = static_cast<float>(sum + o * amp);
        else
            sum += static_cast<float>(o) * amp;
    }
    return sum / max;
}

void OpenSimplexNoise::get_noise_2d_batch(const float* x, const float* y, float* out,
                                          std::size_t n) {
    ensure_contexts();
    fx_.resize(n);
    fy_.resize(n);
    dx_.resize(n);
    dy_.resize(n);
    val_.resize(n);
    for (std::size_t j = 0; j < n; ++j) {
        fx_[j] = x[j] / period;
        fy_[j] = y[j] / period;
        dx_[j] = fx_[j];
        dy_[j] = fy_[j];
    }
    osn_noise2_batch(ctx_[0], dx_.data(), dy_.data(), val_.data(), n);
    for (std::size_t j = 0; j < n; ++j) out[j] = static_cast<float>(val_[j]);

    float amp = 1.0f;
    float max = 1.0f;
    const int oct = std::clamp(octaves, 1, kMaxOctaves);
    for (int i = 1; i < oct; ++i) {
        amp *= persistence;
        max += amp;
        for (std::size_t j = 0; j < n; ++j) {
            fx_[j] *= lacunarity;
            fy_[j] *= lacunarity;
            dx_[j] = fx_[j];
            dy_[j] = fy_[j];
        }
        osn_noise2_batch(ctx_[i], dx_.data(), dy_.data(), val_.data(), n);
        if (octave_in_double) {
            for (std::size_t j = 0; j < n; ++j) out[j] = static_cast<float>(out[j] + val_[j] * amp);
        } else {
            for (std::size_t j = 0; j < n; ++j) out[j] += static_cast<float>(val_[j]) * amp;
        }
    }
    for (std::size_t j = 0; j < n; ++j) out[j] /= max;
}

}  // namespace spritegen
