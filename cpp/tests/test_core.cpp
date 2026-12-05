// Self-contained checks that do not need Godot:
//  * AVX-512 noise kernel == scalar kernel, bit for bit
//  * batched fractal noise == per-point fractal noise, bit for bit
//  * generation is deterministic and the cell map is mirror symmetric
//  * multi-threaded generation matches single-threaded generation
#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>
#include <thread>
#include <vector>

#include "spritegen/generator.hpp"
#include "spritegen/noise.hpp"
#include "spritegen/png.hpp"

using namespace spritegen;

static int failures = 0;
#define CHECK(cond, ...)                                  \
    do {                                                  \
        if (!(cond)) {                                    \
            ++failures;                                   \
            std::fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
            std::fprintf(stderr, __VA_ARGS__);            \
            std::fprintf(stderr, "\n");                   \
        }                                                 \
    } while (0)

static void test_noise_kernel() {
    std::mt19937_64 rng(1234);
    std::uniform_real_distribution<double> d(-300.0, 300.0);
    std::vector<double> x(10007), y(10007), a(10007), b(10007);
    for (std::size_t i = 0; i < x.size(); ++i) {
        x[i] = d(rng);
        y[i] = d(rng);
    }
    // integer lattice, zero and negative zero too
    for (int i = 0; i < 400; ++i) {
        x[i] = (i % 20) - 10;
        y[i] = (i / 20) - 10;
    }
    x[400] = -0.0;
    y[400] = 0.0;
    x[401] = -0.0;
    y[401] = -0.0;
    for (int64_t seed : {0LL, 1LL, -1LL, 123456789LL, -2147483648LL, 2147483647LL}) {
        OsnContext ctx;
        ctx.init(seed);
        osn_noise2_batch(ctx, x.data(), y.data(), a.data(), x.size());
        osn_noise2_batch_scalar(ctx, x.data(), y.data(), b.data(), x.size());
        int bad = 0;
        for (std::size_t i = 0; i < x.size(); ++i) bad += std::memcmp(&a[i], &b[i], sizeof(double)) != 0;
        CHECK(bad == 0, "noise kernel mismatch for seed %lld: %d points", static_cast<long long>(seed), bad);
    }
}

static void test_perm_init() {
    std::mt19937_64 rng(99);
    int bad = 0;
    for (int k = 0; k < 20000; ++k) {
        const int64_t seed = k < 100 ? k - 50 : static_cast<int64_t>(rng());
        OsnContext a, b;
        a.init(seed);
        b.init_reference(seed);
        bad += std::memcmp(a.perm, b.perm, sizeof a.perm) != 0;
    }
    CHECK(bad == 0, "fast permutation init differs from reference for %d seeds", bad);
}

static void test_fractal_batch() {
    OpenSimplexNoise n;
    n.octaves = 5;
    n.period = 30.0f;
    n.persistence = 0.4f;
    n.lacunarity = 3.0f;
    n.set_seed(-12345);
    std::vector<float> x, y;
    for (int j = -1; j <= 130; ++j)
        for (int i = -1; i <= 66; ++i) {
            x.push_back(static_cast<float>(i));
            y.push_back(static_cast<float>(j));
        }
    std::vector<float> out(x.size());
    n.get_noise_2d_batch(x.data(), y.data(), out.data(), x.size());
    int bad = 0;
    float lo = 1, hi = -1;
    for (std::size_t i = 0; i < x.size(); ++i) {
        const float s = n.get_noise_2d(x[i], y[i]);
        bad += std::memcmp(&s, &out[i], sizeof(float)) != 0;
        lo = std::min(lo, s);
        hi = std::max(hi, s);
    }
    CHECK(bad == 0, "batched fractal noise differs in %d points", bad);
    CHECK(lo > -1.0f && hi < 1.0f && hi - lo > 0.3f, "noise range looks wrong: [%f, %f]", lo, hi);
}

static void test_generation() {
    SpriteGenerator g1, g2;
    Image a, b;
    for (uint64_t seed : {0ULL, 1ULL, 42ULL, 4294967295ULL, 1ULL << 40}) {
        for (Params p : {Params{}, Params{10, 10, 12, true}, Params{128, 128, 12, false}, Params{33, 17, 6, true}}) {
            g1.generate(seed, p);
            g1.render(a);
            g2.generate(seed + 1, p);  // dirty the scratch state
            g2.generate(seed, p);
            g2.render(b);
            CHECK(a.rgba == b.rgba, "non-deterministic output for seed %llu", static_cast<unsigned long long>(seed));
            CHECK(g1.name() == g2.name() && !g1.name().empty(), "name mismatch");
            CHECK(a.width == p.width + 2 && a.height == p.height + 2, "bad image size");

            const auto m = g1.cell_map();
            bool sym = true;
            for (int y = 0; y < p.height; ++y)
                for (int x = 0; x < p.width; ++x)
                    sym &= m[y * p.width + x] == m[y * p.width + (p.width - 1 - x)];
            CHECK(sym, "cell map not mirror symmetric (seed %llu)", static_cast<unsigned long long>(seed));

            // the still image is the frame of a zero-amplitude animation
            Image f;
            g1.render_frame(f, 3, 8, 0.0f);
            CHECK(f.rgba == a.rgba, "render_frame(amplitude 0) != render()");
        }
    }
}

static void test_threads() {
    const int n = 256;
    std::vector<std::vector<uint8_t>> single(n), multi(n);
    SpriteGenerator g;
    Image img;
    for (int i = 0; i < n; ++i) {
        g.generate(1000 + i, Params{});
        g.render(img);
        single[i] = img.rgba;
    }
    std::vector<std::thread> pool;
    for (int t = 0; t < 4; ++t)
        pool.emplace_back([&, t] {
            SpriteGenerator gen;
            Image im;
            for (int i = t; i < n; i += 4) {
                gen.generate(1000 + i, Params{});
                gen.render(im);
                multi[i] = im.rgba;
            }
        });
    for (auto& th : pool) th.join();
    CHECK(single == multi, "threaded output differs");
}

static void test_png() {
    Image img;
    img.resize(3, 2);
    img.rgba[0] = 255;
    const auto png = encode_png(img);
    CHECK(png.size() > 40 && png[1] == 'P' && png[2] == 'N' && png[3] == 'G', "png encoding failed");
}

int main() {
    std::printf("noise kernel: %s\n", osn_simd_enabled() ? "AVX-512" : "scalar");
    test_noise_kernel();
    test_perm_init();
    test_fractal_batch();
    test_generation();
    test_threads();
    test_png();
    if (failures) {
        std::fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    std::printf("all core tests passed\n");
    return 0;
}
