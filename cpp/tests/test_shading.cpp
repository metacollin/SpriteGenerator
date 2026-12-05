// Enhanced style: OKLab, ramps, distance transform, silhouette preservation,
// symmetry, and a frozen golden table for the enhanced look.
#include <algorithm>
#include <cinttypes>
#include <cmath>
#include <map>
#include <random>

#include "check.hpp"
#include "spritegen/features.hpp"
#include "spritegen/palette.hpp"
#include "spritegen/pipeline.hpp"
#include "spritegen/render.hpp"
#include "spritegen/shading.hpp"

using namespace spritegen;

TEST_SUITE(palette) {
    const OkLab w = linear_srgb_to_oklab(1, 1, 1);
    CHECK(std::fabs(w.L - 1) < 1e-4 && std::fabs(w.a) < 1e-4 && std::fabs(w.b) < 1e-4, "white -> (1,0,0)");
    const OkLab red = linear_srgb_to_oklab(1, 0, 0);  // reference values from Ottosson's post
    CHECK(std::fabs(red.L - 0.627955) < 1e-4 && std::fabs(red.a - 0.224863) < 1e-4 &&
              std::fabs(red.b - 0.125846) < 1e-4,
          "sRGB red: (%f %f %f)", red.L, red.a, red.b);
    std::mt19937 rng(3);
    std::uniform_real_distribution<double> u(0, 1);
    double worst = 0;
    for (int i = 0; i < 20000; ++i) {
        const double r = u(rng), g = u(rng), b = u(rng);
        double r2, g2, b2;
        oklab_to_linear_srgb(linear_srgb_to_oklab(r, g, b), r2, g2, b2);
        worst = std::max({worst, std::fabs(r - r2), std::fabs(g - g2), std::fabs(b - b2)});
    }
    CHECK(worst < 1e-5, "OKLab round trip error %g", worst);

    // ramps: dark to light, in gamut, clearly separated steps
    SpritePipeline pipe;
    Features f;
    f.style = Style::Enhanced;
    int bad_order = 0, bad_sep = 0;
    for (int ramp : {4, 7, 12}) {
        f.ramp = ramp;
        for (int s = 0; s < 200; ++s) {
            const SpriteModel& m = pipe.build(s, Params{}, f);
            for (const std::vector<uint32_t>* r : {&m.ramps.body, &m.ramps.belly, &m.ramps.accent, &m.ramps.hole}) {
                for (std::size_t k = 1; k < r->size(); ++k) {
                    const OkLab a = rgba_to_oklab((*r)[k - 1]), b = rgba_to_oklab((*r)[k]);
                    bad_order += !(b.L > a.L);
                    bad_sep += delta_e(a, b) < 0.035;
                }
            }
            CHECK(m.ramps.body.size() == static_cast<std::size_t>(ramp), "body ramp length");
        }
    }
    CHECK(bad_order == 0, "ramps not ordered dark to light in %d steps", bad_order);
    CHECK(bad_sep == 0, "%d adjacent ramp steps closer than dE 0.035", bad_sep);
}

TEST_SUITE(edt) {
    std::mt19937 rng(11);
    int bad = 0;
    for (int t = 0; t < 300; ++t) {
        const int w = 1 + rng() % 30, h = 1 + rng() % 30;
        std::vector<uint8_t> in(static_cast<std::size_t>(w) * h);
        for (auto& v : in) v = rng() % 4 != 0;
        in[rng() % in.size()] = 0;  // at least one source
        std::vector<double> d;
        edt_squared(in, w, h, d);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                double best = 1e30;
                for (int yy = 0; yy < h; ++yy)
                    for (int xx = 0; xx < w; ++xx)
                        if (!in[static_cast<std::size_t>(yy) * w + xx])
                            best = std::min(best, static_cast<double>((x - xx) * (x - xx) + (y - yy) * (y - yy)));
                bad += d[static_cast<std::size_t>(y) * w + x] != best;
            }
    }
    CHECK(bad == 0, "EDT differs from brute force in %d cells", bad);
}

TEST_SUITE(enhanced) {
    SpritePipeline pipe;
    SpriteGenerator gen;
    Raster1x raster;
    Image a, b;
    Features f;
    f.style = Style::Enhanced;
    int silhouette = 0;
    for (int s = 0; s < 500; ++s) {
        const Params p{s % 2 ? 45 : 30, 45, 12, s % 9 != 0};
        gen.generate(s, p);
        gen.render(a);
        raster.render_still(pipe.build(s, p, f), b);
        for (std::size_t k = 3; k < a.rgba.size(); k += 4) silhouette += a.rgba[k] != b.rgba[k];
    }
    CHECK(silhouette == 0, "enhanced style changed the silhouette (%d pixels)", silhouette);

    // with light from the top, colours are mirror symmetric except where the
    // outlines of two parts overlap (resolved by draw order)
    long asym = 0, opaque = 0;
    for (Markings mk : {Markings::None, Markings::Belly, Markings::Spots, Markings::Stripes}) {
        Features g = f;
        g.light = Light::Top;
        g.markings = mk;
        g.dither = mk == Markings::Spots;
        for (int s = 0; s < 200; ++s) {
            raster.render_still(pipe.build(s, Params{}, g), b);
            for (int y = 0; y < b.height; ++y)
                for (int x = 0; x < b.width; ++x) {
                    if (b.pixel(x, y)[3] == 0) continue;
                    ++opaque;
                    asym += b.get(x, y) != b.get(b.width - 1 - x, y);
                }
        }
    }
    std::fprintf(stderr, "  light=top: %.4f%% of opaque pixels differ from their mirror\n", 100.0 * asym / opaque);
    CHECK(asym * 1000 < opaque, "too asymmetric: %ld of %ld pixels", asym, opaque);
}

namespace {

struct GoldenEntry {
    const char* id;
    uint64_t hash;
};

const GoldenEntry kEnhancedGolden[] = {
#include "golden_enhanced.inc"
    {nullptr, 0}};

}  // namespace

// Frozen hashes of the enhanced look; any change is a visible change.
// Regenerate deliberately with: spritegen_tests golden_enhanced --print
TEST_SUITE(golden_enhanced) {
    SpritePipeline pipe;
    Raster1x raster;
    Image img;
    std::vector<std::pair<std::string, uint64_t>> got;
    struct Variant {
        const char* name;
        Features f;
    };
    std::vector<Variant> variants;
    {
        Features f;
        f.style = Style::Enhanced;
        variants.push_back({"enh", f});
        Features g = f;
        g.light = Light::Top;
        g.markings = Markings::Stripes;
        g.dither = true;
        variants.push_back({"top-stripes-dither", g});
        Features h = f;
        h.ramp = 4;
        h.markings = Markings::Spots;
        h.outline = OutlineStyle::Black;
        variants.push_back({"ramp4-spots-black", h});
        Features k;
        k.outline = OutlineStyle::Selective;
        variants.push_back({"classic-selective", k});
    }
    for (const Variant& v : variants)
        for (const Params& p : {Params{}, Params{20, 60, 12, true}, Params{64, 32, 6, false}})
            for (uint64_t s : {0ULL, 1ULL, 7ULL, 42ULL, 1337ULL, 4294967295ULL}) {
                raster.render_still(pipe.build(s, p, v.f), img);
                char id[96];
                std::snprintf(id, sizeof id, "%s/%dx%d/s%llu", v.name, p.width, p.height,
                              static_cast<unsigned long long>(s));
                got.push_back({id, image_hash(img)});
            }
    uint64_t chain = 0;
    for (int s = 0; s < 300; ++s) {
        Features f;
        f.style = Style::Enhanced;
        raster.render_still(pipe.build(s, Params{}, f), img);
        chain = sgtest::fnv64(&chain, 8, image_hash(img));
    }
    got.push_back({"bulk/enh/0-299", chain});

    if (sgtest::print_mode()) {
        for (const auto& [id, h] : got) std::printf("    {\"%s\", 0x%016" PRIx64 "ULL},\n", id.c_str(), h);
        return;
    }
    std::map<std::string, uint64_t> table;
    for (const GoldenEntry* e = kEnhancedGolden; e->id; ++e) table[e->id] = e->hash;
    CHECK(table.size() == got.size(), "golden_enhanced has %zu entries, computed %zu", table.size(), got.size());
    int bad = 0;
    for (const auto& [id, h] : got) {
        const auto it = table.find(id);
        if (it == table.end() || it->second != h) {
            if (++bad <= 10) CHECK(false, "enhanced output changed: %s", id.c_str());
        }
    }
}
