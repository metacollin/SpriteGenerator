// HD re-render.
#include <algorithm>
#include <cinttypes>
#include <map>

#include "check.hpp"
#include "spritegen/animation.hpp"
#include "spritegen/hd.hpp"
#include "spritegen/pipeline.hpp"
#include "spritegen/render.hpp"

using namespace spritegen;

TEST_SUITE(hd) {
    SpritePipeline pipe;
    Raster1x r1;
    RasterHD hd;
    Animator anim;
    FramePose pose;
    Image lo, hi, hi2;

    // 1. at rest, the HD pixel at each cell centre has the 1x colour and coverage
    //    (outlines off, so parts do not overlap)
    int cover_bad = 0;
    for (HdColor mode : {HdColor::Vote, HdColor::Cells})
        for (int S : {4, 8})
            for (int s = 0; s < 40; ++s) {
                Features f;
                const SpriteModel& m = pipe.build(s, Params{45, 45, 12, false}, f);
                r1.render_still(m, lo);
                HdSpec spec;
                spec.scale = S;
                spec.color = mode;
                hd.prepare(m, spec);
                Canvas cv;
                cv.w = m.width + 2;
                cv.h = m.height + 2;
                FramePose rest;
                rest.parts.assign(m.parts.size(), PartPose{});
                hd.render(m, rest, cv, hi);
                for (int y = 0; y < lo.height; ++y)
                    for (int x = 0; x < lo.width; ++x)
                        cover_bad += lo.get(x, y) != hi.get(x * S + S / 2, y * S + S / 2);
            }
    CHECK(cover_bad == 0, "HD cell-centre pixels differ from 1x in %d cases", cover_bad);

    // 2. moving by k/S cells moves the HD image by exactly k pixels
    int shift_bad = 0;
    for (int S : {4, 8}) {
        Features f;
        f.style = Style::Enhanced;
        f.eyes = EyeMode::Auto;
        const SpriteModel& m = pipe.build(7, Params{}, f);
        HdSpec spec;
        spec.scale = S;
        hd.prepare(m, spec);
        AnimSpec as;
        as.style = AnimStyle::Float;  // canvas with vertical room
        anim.setup(m, as);
        FramePose a, b;
        a.parts.assign(m.parts.size(), PartPose{});
        hd.render(m, a, anim.canvas(), hi);
        for (int k = 1; k <= 3; ++k) {
            b.parts.assign(m.parts.size(), PartPose{});
            for (PartPose& pp : b.parts) pp.inv = Affine2::moved(0, static_cast<double>(k) / S);
            hd.render(m, b, anim.canvas(), hi2);
            for (int y = 0; y + k < hi.height; ++y)
                for (int x = 0; x < hi.width; ++x) shift_bad += hi.get(x, y) != hi2.get(x, y + k);
        }
    }
    CHECK(shift_bad == 0, "sub-pixel shift is not an exact pixel shift (%d pixels)", shift_bad);

    // 3. symmetry, periodicity and palette
    long asym = 0, opaque = 0;
    int period_bad = 0, foreign = 0;
    for (int s = 0; s < 12; ++s) {
        Features f;
        f.style = Style::Enhanced;
        f.eyes = EyeMode::Auto;
        f.light = Light::Top;
        f.body = s % 3 == 0 ? BodyPlan::Insect : BodyPlan::Classic;
        f.appendages = s % 3 == 0;
        const SpriteModel& m = pipe.build(s, Params{}, f);
        HdSpec spec;
        spec.scale = 4;
        hd.prepare(m, spec);
        AnimSpec as;
        as.style = AnimStyle::Idle;
        as.frames = 8;
        as.glance = false;
        anim.setup(m, as);
        std::vector<uint32_t> pal;
        m.palette(pal);
        for (int fr = 0; fr < 8; fr += 3) {
            anim.pose(fr, pose);
            hd.render(m, pose, anim.canvas(), hi);
            anim.pose(fr + 8, pose);
            hd.render(m, pose, anim.canvas(), hi2);
            period_bad += hi.rgba != hi2.rgba;
            for (int y = 0; y < hi.height; ++y)
                for (int x = 0; x < hi.width; ++x) {
                    const uint32_t c = hi.get(x, y);
                    if (!(c >> 24)) continue;
                    ++opaque;
                    asym += (hi.pixel(hi.width - 1 - x, y)[3] != 0) != true;
                    foreign += !std::binary_search(pal.begin(), pal.end(), c);
                }
        }
    }
    CHECK(period_bad == 0, "HD frames not periodic (%d)", period_bad);
    CHECK(asym * 1000 < opaque, "HD silhouette asymmetric in %ld of %ld pixels", asym, opaque);
    CHECK(foreign == 0, "HD used %d pixels with colours outside the model palette", foreign);

    // 4. --aa only softens the silhouette: inside the hard-edged sprite (all 8
    //    neighbours opaque) every pixel stays opaque - a later part's soft
    //    edge must not punch a translucent hole into an earlier part - and
    //    nothing is drawn more than a pixel away from the hard silhouette
    int holes = 0, stray = 0, soft = 0;
    for (int s = 0; s < 16; ++s) {
        Features f;
        f.style = Style::Enhanced;
        f.eyes = EyeMode::Auto;
        f.body = s % 2 ? BodyPlan::Random : BodyPlan::Classic;
        f.appendages = s % 2;
        const SpriteModel& m = pipe.build(s, Params{}, f);
        AnimSpec as;
        as.style = AnimStyle::Auto;
        as.frames = 6;
        anim.setup(m, as);
        anim.pose(s % 6, pose);
        HdSpec spec;
        spec.scale = 4;
        hd.prepare(m, spec);
        hd.render(m, pose, anim.canvas(), hi);
        spec.aa = true;
        hd.prepare(m, spec);
        hd.render(m, pose, anim.canvas(), hi2);
        const auto opaque_at = [&](int x, int y) {
            return x >= 0 && y >= 0 && x < hi.width && y < hi.height && hi.pixel(x, y)[3] == 255;
        };
        for (int y = 0; y < hi.height; ++y)
            for (int x = 0; x < hi.width; ++x) {
                const int a = hi2.pixel(x, y)[3];
                soft += a > 0 && a < 255;
                bool interior = true, near = false;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) {
                        interior &= opaque_at(x + dx, y + dy);
                        near |= opaque_at(x + dx, y + dy);
                    }
                holes += interior && a != 255;
                stray += !near && a != 0;
            }
    }
    CHECK(holes == 0, "--aa made %d interior pixels translucent", holes);
    CHECK(stray == 0, "--aa drew %d pixels away from the silhouette", stray);
    CHECK(soft > 0, "--aa produced no soft edge pixels");
}

namespace {

struct GoldenEntry {
    const char* id;
    uint64_t hash;
};

const GoldenEntry kHdGolden[] = {
#include "golden_hd.inc"
    {nullptr, 0}};

}  // namespace

// Regenerate deliberately with: spritegen_tests golden_hd --print
TEST_SUITE(golden_hd) {
    SpritePipeline pipe;
    RasterHD hd;
    Animator anim;
    FramePose pose;
    Image img;
    std::vector<std::pair<std::string, uint64_t>> got;
    for (uint64_t s : {3ULL, 107ULL, 301ULL})
        for (int variant = 0; variant < 3; ++variant) {
            Features f;
            f.style = variant ? Style::Enhanced : Style::Classic;
            f.eyes = variant ? EyeMode::Auto : EyeMode::Classic;
            f.body = variant == 2 ? BodyPlan::Random : BodyPlan::Classic;
            f.appendages = variant == 2;
            const SpriteModel& m = pipe.build(s, Params{}, f);
            HdSpec spec;
            spec.scale = 4;
            spec.aa = variant == 1;
            hd.prepare(m, spec);
            AnimSpec as;
            as.style = variant ? AnimStyle::Auto : AnimStyle::Float;
            as.frames = 6;
            anim.setup(m, as);
            uint64_t h = 0;
            for (int fr = 0; fr < 6; ++fr) {
                anim.pose(fr, pose);
                hd.render(m, pose, anim.canvas(), img);
                h = sgtest::fnv64(&h, 8, image_hash(img));
            }
            got.push_back({"v" + std::to_string(variant) + "/s" + std::to_string(s), h});
        }
    if (sgtest::print_mode()) {
        for (const auto& [id, h] : got) std::printf("    {\"%s\", 0x%016" PRIx64 "ULL},\n", id.c_str(), h);
        return;
    }
    std::map<std::string, uint64_t> t;
    for (const GoldenEntry* e = kHdGolden; e->id; ++e) t[e->id] = e->hash;
    CHECK(t.size() == got.size(), "golden_hd has %zu entries, computed %zu", t.size(), got.size());
    for (const auto& [id, h] : got) {
        const auto it = t.find(id);
        CHECK(it != t.end() && it->second == h, "HD output changed: %s", id.c_str());
    }
}
