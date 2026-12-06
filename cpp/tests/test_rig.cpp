// Skeleton creatures: forward kinematics, the flesh field, building and
// fitting, and the clip animation of the rigs.
#include <algorithm>
#include <cinttypes>
#include <cstring>
#include <map>
#include <random>

#include "check.hpp"
#include "spritegen/clips.hpp"
#include "spritegen/export.hpp"
#include "spritegen/pipeline.hpp"
#include "spritegen/render.hpp"
#include "spritegen/skin.hpp"

using namespace spritegen;

namespace {

Features rig_features(View v, int k = 0) {
    Features f;
    f.body = BodyPlan::Humanoid;
    f.view = v;
    f.texture = Texture::Clean;
    f.style = k % 3 == 2 ? Style::Classic : Style::Enhanced;
    f.eyes = k % 3 == 2 ? EyeMode::Classic : EyeMode::Auto;
    f.light = k % 2 ? Light::Top : Light::TopLeft;
    return f;
}

bool same_bits(double a, double b) { return std::memcmp(&a, &b, sizeof a) == 0; }

// opaque pixels whose mirror pixel is transparent
int asym_alpha(const Image& img) {
    int n = 0;
    for (int y = 0; y < img.height; ++y)
        for (int x = 0; x < img.width; ++x)
            n += (img.pixel(x, y)[3] != 0) != (img.pixel(img.width - 1 - x, y)[3] != 0);
    return n;
}

int asym_rgba(const Image& img) {
    int n = 0;
    for (int y = 0; y < img.height; ++y)
        for (int x = 0; x < img.width; ++x) n += img.get(x, y) != img.get(img.width - 1 - x, y);
    return n;
}

}  // namespace

TEST_SUITE(rig_fk) {
    SpritePipeline pipe;
    std::mt19937_64 rng(5);
    std::uniform_real_distribution<double> ang(-0.15, 0.15), pos(-30, 30);
    // 1. mirror twins: equal (left-hand) angles give exactly mirrored bones
    int fk_bad = 0, twins = 0;
    for (int s = 0; s < 40; ++s) {
        const SpriteModel& m = pipe.build(s, Params{}, rig_features(View::Front, s));
        const Rig& r = m.rig;
        CHECK(r.symmetric, "front view is symmetric");
        RigPose p;
        p.angle.assign(r.bones.size(), 0.0);
        for (std::size_t i = 0; i < r.bones.size(); ++i)
            if (r.bones[i].side < 0) p.angle[i] = ang(rng);
        for (std::size_t i = 0; i < r.bones.size(); ++i)
            if (r.bones[i].side > 0) p.angle[i] = p.angle[r.bones[i].twin];
        rig_fk(r, p);
        for (std::size_t i = 0; i < r.bones.size(); ++i) {
            const Bone& b = r.bones[i];
            if (b.side >= 0) continue;
            ++twins;
            const BoneXf &L = p.world[i], &R = p.world[b.twin];
            fk_bad += !same_bits(R.u, -L.u) || !same_bits(R.y, L.y) || !same_bits(R.c, -L.c) || !same_bits(R.s, L.s);
        }
        // centre bones stay on the axis
        for (std::size_t i = 0; i < r.bones.size(); ++i)
            if (r.bones[i].side == 0) fk_bad += p.world[i].u != 0 || p.world[i].c != 0;
    }
    CHECK(twins > 200 && fk_bad == 0, "FK twins not mirror exact: %d of %d", fk_bad, twins);

    // 2. the culled field equals the brute-force field bit for bit, and is
    //    mirror exact for symmetric poses
    int cull_bad = 0, mirror_bad = 0, samples = 0;
    SkinField field;
    for (int s = 0; s < 24; ++s) {
        const View v = s % 2 ? View::Front : View::Side;
        const SpriteModel& m = pipe.build(100 + s, Params{}, rig_features(v, s));
        RigPose p;
        p.angle.assign(m.rig.bones.size(), 0.0);
        if (!m.rig.symmetric)
            for (double& a : p.angle) a = 0.5 * ang(rng);
        rig_fk(m.rig, p);
        for (int layer = -1; layer <= 1; ++layer) {
            field.pose(m.rig, p, layer);
            for (int i = 0; i < 3000; ++i) {
                const double u = pos(rng), y = 22.0 + pos(rng);
                const double a = field.distance(u, y), b = field.distance_brute(u, y);
                cull_bad += !same_bits(a, b);
                if (m.rig.symmetric) mirror_bad += !same_bits(a, field.distance(-u, y));
                ++samples;
            }
        }
    }
    CHECK(cull_bad == 0, "culled field differs from brute force in %d of %d samples", cull_bad, samples);
    CHECK(mirror_bad == 0, "symmetric field not mirror exact in %d samples", mirror_bad);
}

TEST_SUITE(rig_build) {
    SpritePipeline pipe;
    SpriteGenerator gen;
    Raster1x raster;
    Image img;
    int name_bad = 0, fit_bad = 0, ground_bad = 0, sym_bad = 0, eye_bad = 0, orphan = 0, split = 0;
    std::map<int, int> variants;
    for (int s = 0; s < 120; ++s) {
        const View v = s % 2 ? View::Front : View::Side;
        const Params params = s % 5 == 4 ? Params{32, 32, 12, true} : (s % 7 == 6 ? Params{24, 40, 12, true} : Params{});
        const Features f = rig_features(v, s);
        const SpriteModel& m = pipe.build(s, params, f);
        gen.generate(s, params);
        name_bad += m.name != gen.name() || m.rig.empty() || m.rig.view != v;
        ++variants[m.rig.variant];
        raster.render_still(m, img);
        // the rest pose fits the sprite box (the outline may use the 1-cell frame)
        int lowest = -1;
        for (int y = 0; y < img.height; ++y)
            for (int x = 0; x < img.width; ++x) {
                if (!img.pixel(x, y)[3]) continue;
                fit_bad += x < 0 || y < 0 || x > params.width + 1 || y > params.height + 1;
                lowest = std::max(lowest, y);
            }
        // soles on the bottom row: its outline is the canvas' last row
        ground_bad += lowest != params.height + 1;
        if (m.rig.symmetric) sym_bad += asym_alpha(img) + (f.light == Light::Top ? asym_rgba(img) : 0);
        // eye stamps lie inside the flesh at rest
        SkinRaster sr;
        std::vector<SkinCell> cells;
        RigPose p;
        rig_fk(m.rig, p);
        sr.render(m, p, {}, 0, cells);
        std::vector<uint8_t> cov(static_cast<std::size_t>(params.width + 8) * (params.height + 8), 0);
        const auto at = [&](int x, int y) -> uint8_t& {
            return cov[static_cast<std::size_t>(y + 4) * (params.width + 8) + (x + 4)];
        };
        for (const SkinCell& c : cells) at(c.x, c.y) = 1;
        for (const RigEye& e : m.rig.eyes)
            for (const ModelCell& c : e.stamp) eye_bad += !at(c.x, c.y);
        // no orphan cells; the body layer is one piece (8-connected: thin
        // limbs are pixel lines)
        for (const SkinCell& c : cells) {
            bool nb = false;
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx) nb |= (dx || dy) && at(c.x + dx, c.y + dy);
            orphan += !nb;
        }
        std::vector<std::pair<int, int>> stack;
        if (!cells.empty()) {
            stack.push_back({cells[0].x, cells[0].y});
            at(cells[0].x, cells[0].y) = 2;
        }
        int reached = 0;
        while (!stack.empty()) {
            auto [x, y] = stack.back();
            stack.pop_back();
            ++reached;
            const int d[8][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {1, -1}, {-1, 1}, {-1, -1}};
            for (const auto& k : d)
                if (at(x + k[0], y + k[1]) == 1) {
                    at(x + k[0], y + k[1]) = 2;
                    stack.push_back({x + k[0], y + k[1]});
                }
        }
        split += reached != static_cast<int>(cells.size());
    }
    CHECK(name_bad == 0, "rig name / build problems: %d", name_bad);
    CHECK(fit_bad == 0, "%d rest-pose pixels outside the sprite box", fit_bad);
    CHECK(ground_bad == 0, "%d rigs do not stand on the bottom row", ground_bad);
    CHECK(sym_bad == 0, "front views not mirror symmetric (%d pixels)", sym_bad);
    CHECK(eye_bad == 0, "%d eye cells outside the flesh at rest", eye_bad);
    CHECK(orphan == 0, "%d orphan skin cells", orphan);
    CHECK(split == 0, "%d body layers are not one piece", split);
    CHECK(variants.size() >= 5, "only %zu humanoid variants in 120 seeds", variants.size());

    // the model is reused: a rig, then a CA sprite, then the rig again
    Image a, b;
    pipe.build(7, Params{}, rig_features(View::Side));
    raster.render_still(pipe.model(), a);
    Features ca;
    ca.body = BodyPlan::Beast;
    ca.appendages = true;
    pipe.build(7, Params{}, ca);
    CHECK(pipe.model().rig.empty(), "a CA build keeps the rig");
    pipe.build(7, Params{}, rig_features(View::Side));
    raster.render_still(pipe.model(), b);
    CHECK(a.rgba == b.rgba, "rig build depends on the previous model");
    // below 20 cells: a CA creature
    CHECK(pipe.build(7, Params{16, 16, 12, true}, rig_features(View::Side)).rig.empty(), "tiny sprites fall back");
}

TEST_SUITE(rig_anim) {
    SpritePipeline pipe;
    Animator anim;
    Raster1x raster;
    FramePose pose, pose2;
    Image a, b;
    std::vector<ClipSpec> all;
    parse_clips("all", all);
    AnimSpec base;
    int touching = 0, gait_bad = 0, sym_bad = 0, feet_bad = 0, shift_bad = 0, frames = 0, foreign = 0;
    for (int s = 0; s < 40; ++s) {
        const View v = s % 2 ? View::Front : View::Side;
        Features f = rig_features(v, s);
        f.light = Light::Top;
        const SpriteModel& m = pipe.build(200 + s, Params{}, f);
        const Canvas cv = canvas_for_clips(all, base, m.width, m.height);
        std::vector<uint32_t> pal;
        m.palette(pal);
        for (const ClipSpec& c : all) {
            fit_clip(anim, raster, m, c, base, cv);
            const ClipInfo& in = anim.clip_info();
            const int F = anim.frames();
            for (int fr = 0; fr < F; ++fr) {
                anim.pose(fr, pose);
                raster.render(m, pose, cv, a);
                ++frames;
                touching += touches_border(a);
                for (int y = 0; y < a.height; ++y)
                    for (int x = 0; x < a.width; ++x) {
                        const uint32_t col = a.get(x, y);
                        if (col >> 24) foreign += !std::binary_search(pal.begin(), pal.end(), col);
                    }
                // front views: one-shots are symmetric, gaits mirror after half a cycle
                if (m.rig.symmetric && !in.loop) sym_bad += asym_alpha(a);
                if (m.rig.symmetric && in.loop && c.kind != ClipKind::Idle && F % 2 == 0 && in.cycles % 2 == 1 &&
                    fr < F / 2) {
                    anim.pose(fr + F / 2, pose2);
                    raster.render(m, pose2, cv, b);
                    for (int y = 0; y < a.height; ++y)
                        for (int x = 0; x < a.width; ++x) gait_bad += a.get(x, y) != b.get(a.width - 1 - x, y);
                }
                // walking: a foot is always on the ground row (its outline below it)
                if (c.kind == ClipKind::Walk) {
                    int lowest = -1;
                    for (int y = 0; y < a.height; ++y)
                        for (int x = 0; x < a.width; ++x)
                            if (a.pixel(x, y)[3]) lowest = y;
                    feet_bad += lowest != cv.oy + m.height;
                }
            }
        }
        // an integer root move shifts the frame exactly
        anim.setup_clip(m, all[0], base, cv);
        anim.pose(3, pose);
        raster.render(m, pose, cv, a);
        pose.rig.root_du += 2;
        pose.rig.root_dy -= 1;
        raster.render(m, pose, cv, b);
        for (int y = 1; y < a.height; ++y)
            for (int x = 0; x + 2 < a.width; ++x) shift_bad += a.get(x, y) != b.get(x + 2, y - 1);
    }
    CHECK(touching == 0, "%d rig frames touch the canvas border", touching);
    CHECK(foreign == 0, "%d rig pixels use colours outside the model palette", foreign);
    CHECK(sym_bad == 0, "front-view one-shots not symmetric (%d pixels)", sym_bad);
    CHECK(gait_bad == 0, "front-view gaits: frame t+F/2 is not the mirror of frame t (%d pixels)", gait_bad);
    CHECK(feet_bad == 0, "%d walk frames without a foot on the ground row", feet_bad);
    CHECK(shift_bad == 0, "an integer root move is not an exact shift (%d pixels)", shift_bad);
    std::fprintf(stderr, "  %d rig frames checked\n", frames);
}

namespace {

struct GoldenEntry {
    const char* id;
    uint64_t hash;
};

const GoldenEntry kRigGolden[] = {
#include "golden_rig.inc"
    {nullptr, 0}};

}  // namespace

// Regenerate deliberately with: spritegen_tests golden_rig --print
TEST_SUITE(golden_rig) {
    Exporter ex;
    ExportOutput out;
    std::vector<std::pair<std::string, uint64_t>> got;
    for (uint64_t s : {1ULL, 42ULL, 777ULL})
        for (int v = 0; v < 4; ++v) {
            ExportSpec spec;
            parse_clips("all", spec.clips);
            spec.features = rig_features(v % 2 ? View::Front : View::Side, v);
            if (v == 3) spec.params = Params{32, 40, 12, true};
            ex.run(s, spec, out, false);
            got.push_back({"v" + std::to_string(v) + "/s" + std::to_string(s), out.digest});
        }
    if (sgtest::print_mode()) {
        for (const auto& [id, h] : got) std::printf("    {\"%s\", 0x%016" PRIx64 "ULL},\n", id.c_str(), h);
        return;
    }
    std::map<std::string, uint64_t> t;
    for (const GoldenEntry* e = kRigGolden; e->id; ++e) t[e->id] = e->hash;
    CHECK(t.size() == got.size(), "golden_rig has %zu entries, computed %zu", t.size(), got.size());
    for (const auto& [id, h] : got) {
        const auto it = t.find(id);
        CHECK(it != t.end() && it->second == h, "rig output changed: %s", id.c_str());
    }
}
