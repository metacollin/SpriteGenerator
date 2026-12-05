// Golden regression table for the classic (Godot-exact) output.
//
// The table in golden_classic.inc was generated from the original port
// (commit fa7fe84) with `spritegen_tests golden --print` and must never change:
// any difference means the classic output changed. Regenerating it is only
// allowed in a dedicated commit that explains why.
#include <cinttypes>
#include <map>
#include <string>
#include <vector>

#include "check.hpp"
#include "spritegen/generator.hpp"

using namespace spritegen;

namespace {

struct GoldenEntry {
    const char* id;
    uint64_t img;
    uint64_t meta;
};

const GoldenEntry kGolden[] = {
#include "golden_classic.inc"
    {nullptr, 0, 0}};

uint64_t hash_image(const Image& img) {
    const int32_t wh[2] = {img.width, img.height};
    uint64_t h = sgtest::fnv64(wh, sizeof wh);
    return sgtest::fnv64(img.rgba.data(), img.rgba.size(), h);
}

uint64_t hash_meta(const SpriteGenerator& gen) {
    std::string s = gen.name();
    s += '|';
    for (const auto& l : gen.layers()) {
        s += std::to_string(l.lifetime);
        s += l.eye ? ":1" : ":0";
        s += l.negative ? ":1," : ":0,";
    }
    return sgtest::fnv64(s);
}

struct Result {
    std::string id;
    uint64_t img, meta;
};

std::string params_id(const Params& p) {
    return std::to_string(p.width) + "x" + std::to_string(p.height) + "c" + std::to_string(p.colors) +
           (p.outline ? "o" : "n");
}

void still(std::vector<Result>& out, SpriteGenerator& gen, uint64_t seed, const Params& p) {
    Image img;
    gen.generate(seed, p);
    gen.render(img);
    out.push_back({params_id(p) + "/s" + std::to_string(seed), hash_image(img), hash_meta(gen)});
}

std::vector<Result> compute_cases() {
    std::vector<Result> out;
    SpriteGenerator gen;
    Image img;

    // The Godot reference matrix (cpp/tests/godot/reference.gd).
    const int sizes[][3] = {{45, 45, 1}, {45, 45, 0}, {10, 10, 1}, {128, 128, 1},
                            {20, 60, 1}, {64, 32, 0}, {33, 17, 1}, {11, 90, 1}};
    const uint64_t seeds[] = {0, 1, 2, 3, 42, 1337, 65535, 123456789, 2147483647ULL, 2147483648ULL,
                              3000000000ULL, 4294967295ULL};
    for (const auto& sz : sizes)
        for (uint64_t s : seeds) still(out, gen, s, Params{sz[0], sz[1], 12, sz[2] != 0});

    // palette sizes
    for (int c : {2, 3, 6, 32, 256})
        for (uint64_t s : {5ULL, 77ULL, 9001ULL}) still(out, gen, s, Params{45, 45, c, true});

    // degenerate and odd/even sizes
    const int odd[][2] = {{1, 1}, {1, 5}, {2, 2}, {3, 3}, {4, 7}, {5, 1}, {44, 45}, {46, 45}};
    for (const auto& sz : odd)
        for (uint64_t s : {0ULL, 31ULL, 4242ULL}) {
            still(out, gen, s, Params{sz[0], sz[1], 12, true});
            still(out, gen, s, Params{sz[0], sz[1], 12, false});
        }

    // 64-bit seeds
    for (uint64_t s : {1ULL << 40, ~0ULL, 0x123456789abcdefULL}) still(out, gen, s, Params{});

    // classic bob animation strips
    for (int frames : {2, 8, 13})
        for (float amp : {0.0f, 1.0f, 2.0f, 3.5f})
            for (uint64_t s : {3ULL, 64ULL, 777ULL}) {
                gen.generate(s, Params{});
                gen.render_strip(img, frames, amp);
                char id[64];
                std::snprintf(id, sizeof id, "strip/f%d/a%.1f/s%llu", frames, amp,
                              static_cast<unsigned long long>(s));
                out.push_back({id, hash_image(img), hash_meta(gen)});
            }

    // nearest upscale
    for (int k : {2, 3})
        for (uint64_t s : {10ULL, 20ULL}) {
            gen.generate(s, Params{});
            gen.render(img);
            out.push_back({"upscale/x" + std::to_string(k) + "/s" + std::to_string(s), hash_image(upscale(img, k)),
                           hash_meta(gen)});
        }

    // a 3x2 sheet
    {
        Image sheet, tile;
        sheet.resize(47 * 3, 47 * 2);
        for (int i = 0; i < 6; ++i) {
            gen.generate(100 + i, Params{});
            gen.render(tile);
            blit(sheet, tile, (i % 3) * 47, (i / 3) * 47);
        }
        out.push_back({"sheet/3x2", hash_image(sheet), 0});
    }

    // bulk chained hashes
    auto bulk = [&](const char* id, uint64_t first, uint64_t count, const Params& p) {
        uint64_t hi = 1469598103934665603ULL, hm = hi;
        for (uint64_t s = first; s < first + count; ++s) {
            gen.generate(s, p);
            gen.render(img);
            const uint64_t a = hash_image(img), b = hash_meta(gen);
            hi = sgtest::fnv64(&a, sizeof a, hi);
            hm = sgtest::fnv64(&b, sizeof b, hm);
        }
        out.push_back({id, hi, hm});
    };
    bulk("bulk/45x45o/0-4999", 0, 5000, Params{});
    bulk("bulk/45x45n/0-999", 0, 1000, Params{45, 45, 12, false});
    bulk("bulk/128x128o/0-499", 0, 500, Params{128, 128, 12, true});
    return out;
}

}  // namespace

TEST_SUITE(golden) {
    const std::vector<Result> results = compute_cases();
    if (sgtest::print_mode()) {
        for (const Result& r : results)
            std::printf("    {\"%s\", 0x%016" PRIx64 "ULL, 0x%016" PRIx64 "ULL},\n", r.id.c_str(), r.img, r.meta);
        return;
    }
    std::map<std::string, const GoldenEntry*> table;
    for (const GoldenEntry* e = kGolden; e->id; ++e) table[e->id] = e;
    CHECK(table.size() == results.size(), "golden table has %zu entries, computed %zu cases", table.size(),
          results.size());
    int bad = 0;
    for (const Result& r : results) {
        const auto it = table.find(r.id);
        if (it == table.end()) {
            CHECK(false, "case %s missing from golden table", r.id.c_str());
            continue;
        }
        if (it->second->img != r.img || it->second->meta != r.meta) {
            if (++bad <= 20)
                CHECK(false, "classic output changed: %s (image %s, name/layers %s)", r.id.c_str(),
                      it->second->img == r.img ? "same" : "DIFFERENT",
                      it->second->meta == r.meta ? "same" : "DIFFERENT");
            else
                ++sgtest::failures();
        }
    }
}

// Structural invariants of the classic output that later features rely on.
TEST_SUITE(classic_invariants) {
    SpriteGenerator gen;
    Image img, frame;
    struct Case {
        int w, h, seeds;
    };
    const Case cases[] = {{45, 45, 2000}, {10, 10, 2000}, {128, 128, 200}, {33, 17, 2000}, {1, 1, 200}, {46, 45, 2000}};
    for (const Case& c : cases) {
        for (int outline = 0; outline < 2; ++outline) {
            int asym = 0, frame_diff = 0;
            for (int s = 0; s < c.seeds; ++s) {
                gen.generate(static_cast<uint64_t>(s) * 7919u, Params{c.w, c.h, 12, outline != 0});
                gen.render(img);
                // alpha is mirror symmetric (colours are not: left/right highlights
                // are applied in a fixed order in ColorFiller._get_color)
                for (int y = 0; y < img.height; ++y)
                    for (int x = 0; x < img.width; ++x)
                        asym += img.pixel(x, y)[3] != img.pixel(img.width - 1 - x, y)[3];
                if (s % 10 == 0) {
                    gen.render_frame(frame, s % 7, 7, 0.0f);
                    frame_diff += frame.rgba != img.rgba;
                }
            }
            CHECK(asym == 0, "%dx%d outline=%d: %d asymmetric alpha pixels", c.w, c.h, outline, asym);
            CHECK(frame_diff == 0, "%dx%d outline=%d: render_frame(amplitude 0) != render() in %d cases", c.w,
                  c.h, outline, frame_diff);
        }
    }
}
