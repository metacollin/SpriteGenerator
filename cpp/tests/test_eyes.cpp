// Eyes and the idle animation.
#include <algorithm>
#include <cinttypes>
#include <cstring>
#include <map>

#include "check.hpp"
#include "spritegen/animation.hpp"
#include "spritegen/pipeline.hpp"
#include "spritegen/render.hpp"

using namespace spritegen;

namespace {

bool alpha_symmetric(const Image& img) {
    for (int y = 0; y < img.height; ++y)
        for (int x = 0; x < img.width; ++x)
            if (img.pixel(x, y)[3] != img.pixel(img.width - 1 - x, y)[3]) return false;
    return true;
}

long changed(const Image& a, const Image& b) {
    long n = 0;
    for (std::size_t k = 0; k < a.rgba.size(); k += 4) n += std::memcmp(&a.rgba[k], &b.rgba[k], 4) != 0;
    return n;
}

}  // namespace

TEST_SUITE(eyes) {
    SpritePipeline pipe;
    SpriteGenerator gen;
    Raster1x raster;
    Image a, b;
    int silhouette = 0, with_eyes = 0, twin_bad = 0;
    for (int s = 0; s < 400; ++s) {
        Features f;
        f.style = s % 2 ? Style::Enhanced : Style::Classic;
        f.eyes = EyeMode::Auto;
        f.light = Light::Top;
        const Params p{s % 3 ? 45 : 31, 45, 12, s % 5 != 0};
        gen.generate(s, p);
        gen.render(a);
        const SpriteModel& m = pipe.build(s, p, f);
        raster.render_still(m, b);
        for (std::size_t k = 3; k < a.rgba.size(); k += 4) silhouette += a.rgba[k] != b.rgba[k];
        with_eyes += !m.eyes.empty();
        // twin eyes are mirror images at neutral gaze (light from the top)
        for (const EyeDesc& e : m.eyes) {
            const Part& part = m.parts[e.part];
            if (part.twin < 0 || part.twin == e.part) continue;
            for (const ModelCell& c : part.cells) {
                const int mx = m.width - 1 - c.x;
                twin_bad += m.label_at(mx, c.y) != part.twin || m.rgba_at(mx, c.y) != c.rgba;
            }
        }
    }
    CHECK(silhouette == 0, "eyes changed the silhouette (%d pixels)", silhouette);
    CHECK(with_eyes >= 380, "only %d of 400 sprites got eyes", with_eyes);
    CHECK(twin_bad == 0, "%d eye cells differ from their mirror image", twin_bad);

    // --eyes none removes the classic darkened pupils but keeps the shape
    Features none;
    none.eyes = EyeMode::None;
    int pupils = 0;
    for (int s = 0; s < 100; ++s)
        for (const Part& p : pipe.build(s, Params{}, none).parts)
            for (const ModelCell& c : p.cells) pupils += (c.flags & ModelCell::kClassicPupil) != 0;
    CHECK(pupils == 0, "--eyes none left %d classic pupil cells", pupils);
}

TEST_SUITE(anim_idle) {
    SpritePipeline pipe;
    Animator anim;
    Raster1x raster;
    FramePose pose;
    Image a, b, prev;
    int asym = 0, period = 0, blink_seen = 0, seam_bad = 0, sprites = 0;
    for (int s = 0; s < 150; ++s) {
        Features f;
        f.style = Style::Enhanced;
        f.eyes = EyeMode::Auto;
        const SpriteModel& m = pipe.build(s, Params{}, f);
        AnimSpec spec;
        spec.style = AnimStyle::Idle;
        spec.glance = false;  // glances may look sideways; everything else is symmetric
        anim.setup(m, spec);
        const int F = anim.frames();
        std::vector<long> diffs;
        for (int fr = 0; fr < F; ++fr) {
            anim.pose(fr, pose);
            raster.render(m, pose, anim.canvas(), a);
            asym += !alpha_symmetric(a);
            for (const EyeState& e : pose.eyes) blink_seen += e.closure >= 0.85f;
            if (fr > 0) diffs.push_back(changed(prev, a));
            prev = a;
            anim.pose(fr + F, pose);
            raster.render(m, pose, anim.canvas(), b);
            period += a.rgba != b.rgba;
        }
        // the loop seam is no bigger a jump than a typical frame step
        anim.pose(0, pose);
        raster.render(m, pose, anim.canvas(), b);
        const long seam = changed(prev, b);
        const long largest = diffs.empty() ? 0 : *std::max_element(diffs.begin(), diffs.end());
        seam_bad += seam > largest;
        ++sprites;
    }
    CHECK(asym == 0, "idle frames with asymmetric silhouette: %d", asym);
    CHECK(period == 0, "idle frame f+F != frame f in %d cases", period);
    CHECK(blink_seen >= sprites, "too few closed-eye frames (%d)", blink_seen);
    CHECK(seam_bad == 0, "%d loops jump at the seam", seam_bad);
}

namespace {

struct GoldenEntry {
    const char* id;
    uint64_t hash;
};

const GoldenEntry kCreatureGolden[] = {
#include "golden_creature.inc"
    {nullptr, 0}};

void check_golden(const char* what, const GoldenEntry* table, const std::vector<std::pair<std::string, uint64_t>>& got) {
    if (sgtest::print_mode()) {
        for (const auto& [id, h] : got) std::printf("    {\"%s\", 0x%016" PRIx64 "ULL},\n", id.c_str(), h);
        return;
    }
    std::map<std::string, uint64_t> t;
    for (const GoldenEntry* e = table; e->id; ++e) t[e->id] = e->hash;
    CHECK(t.size() == got.size(), "%s: table has %zu entries, computed %zu", what, t.size(), got.size());
    int bad = 0;
    for (const auto& [id, h] : got) {
        const auto it = t.find(id);
        if ((it == t.end() || it->second != h) && ++bad <= 10) CHECK(false, "%s changed: %s", what, id.c_str());
    }
}

}  // namespace

// Frozen hashes of the eyes and the idle animation.
// Regenerate deliberately with: spritegen_tests golden_creature --print
TEST_SUITE(golden_creature) {
    SpritePipeline pipe;
    Animator anim;
    Raster1x raster;
    FramePose pose;
    Image img;
    std::vector<std::pair<std::string, uint64_t>> got;
    for (int style = 0; style < 2; ++style)
        for (uint64_t s : {0ULL, 3ULL, 42ULL, 104ULL, 107ULL, 111ULL, 1337ULL, 99999ULL}) {
            Features f;
            f.style = style ? Style::Enhanced : Style::Classic;
            f.eyes = EyeMode::Auto;
            const SpriteModel& m = pipe.build(s, Params{}, f);
            AnimSpec spec;
            spec.style = AnimStyle::Idle;
            anim.setup(m, spec);
            uint64_t h = 0;
            for (int fr = 0; fr < anim.frames(); ++fr) {
                anim.pose(fr, pose);
                raster.render(m, pose, anim.canvas(), img);
                h = sgtest::fnv64(&h, 8, image_hash(img));
            }
            got.push_back({std::string(style ? "enh" : "classic") + "/idle/s" + std::to_string(s), h});
        }
    check_golden("golden_creature", kCreatureGolden, got);
}
