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
#include "spritegen/hd.hpp"
#include "spritegen/pipeline.hpp"
#include "spritegen/render.hpp"
#include "spritegen/skin.hpp"

using namespace spritegen;

namespace {

// archetype and view of case k: humanoids (side / front) and quadrupeds
// (side / front / top) in turn
struct RigCase {
    BodyPlan body;
    View view;
};
RigCase rig_case(int k) {
    static constexpr RigCase kCases[] = {{BodyPlan::Humanoid, View::Side},  {BodyPlan::Humanoid, View::Front},
                                         {BodyPlan::Quadruped, View::Side}, {BodyPlan::Quadruped, View::Front},
                                         {BodyPlan::Quadruped, View::Top},  {BodyPlan::Serpent, View::Side},
                                         {BodyPlan::Serpent, View::Top},    {BodyPlan::Fish, View::Side},
                                         {BodyPlan::Fish, View::Top},       {BodyPlan::Bird, View::Side},
                                         {BodyPlan::Bird, View::Front},     {BodyPlan::Bird, View::Top},
                                         {BodyPlan::Spider, View::Top},     {BodyPlan::Spider, View::Side},
                                         {BodyPlan::Spider, View::Front},   {BodyPlan::Plant, View::Front},
                                         {BodyPlan::Freeform, View::Front}, {BodyPlan::Freeform, View::Top},
                                         {BodyPlan::Freeform, View::Side}};
    return kCases[k % 19];
}
constexpr int kRigCases = 19;

// creatures standing on the ground (not top views, not fish)
bool grounded(const RigCase& rc) { return rc.view != View::Top && rc.body != BodyPlan::Fish; }

Features rig_features(View v, int k = 0, BodyPlan body = BodyPlan::Humanoid) {
    Features f;
    f.body = body;
    f.view = v;
    f.texture = Texture::Clean;
    // (the style only picks the outline colours of skeleton creatures)
    f.style = k % 3 == 2 ? Style::Classic : Style::Enhanced;
    f.light = k % 2 ? Light::Top : Light::TopLeft;
    return f;
}

// exactly equal (== : bit for bit, except that +0 and -0 count as equal)
bool same_bits(double a, double b) { return a == b; }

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
    for (int s = 0; s < 60; ++s) {
        static constexpr int kSymmetric[12] = {1, 3, 4, 6, 8, 10, 11, 12, 14, 15, 16, 17};  // front and top views
        const RigCase rc = rig_case(kSymmetric[s % 12]);
        const SpriteModel& m = pipe.build(s, Params{}, rig_features(rc.view, s, rc.body));
        const Rig& r = m.rig;
        CHECK(r.symmetric, "front / top views are symmetric");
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
    for (int s = 0; s < 48; ++s) {
        const RigCase rc = rig_case(s);
        const View v = rc.view;
        Features f = rig_features(v, s, rc.body);
        f.texture = s % 3 ? Texture::Organic : Texture::Clean;
        const SpriteModel& m = pipe.build(100 + s, Params{}, f);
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
    for (int s = 0; s < 256; ++s) {
        const RigCase rc = rig_case(s);
        const View v = rc.view;
        const Params params = s % 5 == 4 ? Params{32, 32, 12, true} : (s % 7 == 6 ? Params{24, 40, 12, true} : Params{});
        Features f = rig_features(v, s, rc.body);
        f.texture = s % 3 ? Texture::Organic : Texture::Clean;
        const SpriteModel& m = pipe.build(s, params, f);
        gen.generate(s, params);
        name_bad += m.name != gen.name() || m.rig.empty() || m.rig.view != v;
        ++variants[static_cast<int>(m.rig.type) * 16 + m.rig.variant];
        raster.render_still(m, img);
        // the rest pose fits the sprite box (the outline may use the 1-cell frame)
        int lowest = -1;
        for (int y = 0; y < img.height; ++y)
            for (int x = 0; x < img.width; ++x) {
                if (!img.pixel(x, y)[3]) continue;
                fit_bad += x < 0 || y < 0 || x > params.width + 1 || y > params.height + 1;
                lowest = std::max(lowest, y);
            }
        // soles on the bottom row: its outline is the canvas' last row (top
        // views and fish have no ground: they only fit the box)
        ground_bad += grounded(rc) && lowest != params.height + 1;
        if (m.rig.symmetric) sym_bad += asym_alpha(img) + (f.light == Light::Top ? asym_rgba(img) : 0);
        // skeleton creatures have no eyes; the body layer at rest
        eye_bad += !m.eyes.empty();
        SkinRaster sr;
        std::vector<SkinCell> cells;
        RigPose p;
        rig_fk(m.rig, p);
        sr.render(m, p, 0, cells);
        std::vector<uint8_t> cov(static_cast<std::size_t>(params.width + 8) * (params.height + 8), 0);
        const auto at = [&](int x, int y) -> uint8_t& {
            return cov[static_cast<std::size_t>(y + 4) * (params.width + 8) + (x + 4)];
        };
        for (const SkinCell& c : cells) at(c.x, c.y) = 1;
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
    CHECK(eye_bad == 0, "%d skeleton creatures with eyes", eye_bad);
    CHECK(orphan == 0, "%d orphan skin cells", orphan);
    CHECK(split == 0, "%d body layers are not one piece", split);
    CHECK(variants.size() >= 26, "only %zu archetype variants in 256 seeds", variants.size());

    // the model is reused: a rig, then a CA sprite, then the rig again
    // (organic: its texture is built from the rest pose)
    Image a, b;
    Features org = rig_features(View::Side);
    org.texture = Texture::Organic;
    pipe.build(7, Params{}, org);
    pipe.build(7, Params{}, org);
    raster.render_still(pipe.model(), a);
    pipe.build(8, Params{}, rig_features(View::Front));
    pipe.build(7, Params{}, org);
    raster.render_still(pipe.model(), b);
    CHECK(a.rgba == b.rgba, "organic rig build depends on the previous model");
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
    int split = 0;
    for (int s = 0; s < 96; ++s) {
        const RigCase rc = rig_case(s);
        const View v = rc.view;
        Features f = rig_features(v, s, rc.body);
        f.light = Light::Top;
        f.texture = s % 3 ? Texture::Organic : Texture::Clean;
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
                // front views: one-shots are symmetric; gaits either alternate
                // (frame t+F/2 is the mirror of frame t) or move both sides
                // together (wing beats: every frame is symmetric)
                if (m.rig.symmetric && !in.loop) sym_bad += asym_alpha(a);
                if (m.rig.symmetric && in.loop && c.kind != ClipKind::Idle && F % 2 == 0 && in.cycles % 2 == 1 &&
                    fr < F / 2) {
                    anim.pose(fr + F / 2, pose2);
                    raster.render(m, pose2, cv, b);
                    int mirror = 0;
                    for (int y = 0; y < a.height; ++y)
                        for (int x = 0; x < a.width; ++x) mirror += a.get(x, y) != b.get(a.width - 1 - x, y);
                    gait_bad += std::min(mirror, asym_rgba(a) + asym_rgba(b));
                }
                // walking: a foot is always on the ground row (its outline below
                // it); a side-view serpent lies on it in every loop frame
                const bool snake = rc.body == BodyPlan::Serpent;
                // they hop (freeform creatures without a pair of legs too)
                int legs = 0;
                for (const RigLimb& l : m.rig.limbs) legs += l.kind == RigLimb::Leg;
                const bool hops = rc.body == BodyPlan::Bird || rc.body == BodyPlan::Plant ||
                                  (rc.body == BodyPlan::Freeform && legs < 2);
                // the whole creature is one piece: thin limbs stay attached
                {
                    std::vector<uint8_t> seen(a.rgba.size() / 4, 0);
                    int first = -1, total = 0;
                    for (int i = 0; i < static_cast<int>(seen.size()); ++i)
                        if (a.rgba[i * 4 + 3]) {
                            ++total;
                            if (first < 0) first = i;
                        }
                    std::vector<int> st;
                    if (first >= 0) {
                        st.push_back(first);
                        seen[first] = 1;
                    }
                    int reached = 0;
                    while (!st.empty()) {
                        const int i = st.back();
                        st.pop_back();
                        ++reached;
                        const int x = i % a.width, y = i / a.width;
                        for (int dy = -1; dy <= 1; ++dy)
                            for (int dx = -1; dx <= 1; ++dx) {
                                const int xx = x + dx, yy = y + dy;
                                if (xx < 0 || yy < 0 || xx >= a.width || yy >= a.height) continue;
                                const int j = yy * a.width + xx;
                                if (!seen[j] && a.rgba[j * 4 + 3]) {
                                    seen[j] = 1;
                                    st.push_back(j);
                                }
                            }
                    }
                    split += reached != total;
                }
                if (grounded(rc) && !hops && (c.kind == ClipKind::Walk || (snake && in.loop))) {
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
    CHECK(split == 0, "%d rig frames fall apart into several pieces", split);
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
        for (int v = 0; v < kRigCases; ++v) {
            ExportSpec spec;
            parse_clips("all", spec.clips);
            const RigCase rc = rig_case(v);
            spec.features = rig_features(rc.view, v, rc.body);
            spec.features.texture = v % 2 == 0 ? Texture::Organic : Texture::Clean;
            if (v == 3) spec.params = Params{32, 40, 12, true};
            if (v == 5) spec.features.markings = Markings::Stripes;
            if (v == 6) spec.features.markings = Markings::Spots;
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

TEST_SUITE(rig_hd) {
    SpritePipeline pipe;
    Raster1x r1;
    RasterHD hd;
    Animator anim;
    FramePose pose;
    Image lo, hi, hi2;
    // 1. odd scales: the HD pixel at a cell centre samples exactly the 1x
    //    cell centre, so fills agree (outlines off)
    long cells = 0, cover_bad = 0, colour_bad = 0;
    for (int s = 0; s < 16; ++s)
        for (int S : {3, 5}) {
            Features f = rig_features(s % 2 ? View::Front : View::Side, s);
            f.texture = s % 4 < 2 ? Texture::Organic : Texture::Clean;
            SpriteModel m = pipe.build(300 + s, Params{}, f);
            for (Part& p : m.parts) p.outline = false;
            r1.render_still(m, lo);
            HdSpec spec;
            spec.scale = S;
            hd.prepare(m, spec);
            Canvas cv;
            cv.w = m.width + 2;
            cv.h = m.height + 2;
            FramePose rest;
            rest.parts.assign(m.parts.size(), PartPose{});
            hd.render(m, rest, cv, hi);
            for (int y = 0; y < lo.height; ++y)
                for (int x = 0; x < lo.width; ++x) {
                    const uint32_t a = lo.get(x, y), b = hi.get(x * S + S / 2, y * S + S / 2);
                    if (!(a >> 24) && !(b >> 24)) continue;
                    ++cells;
                    cover_bad += !(a >> 24) != !(b >> 24);
                    colour_bad += (a >> 24) && (b >> 24) && a != b;
                }
        }
    // the 1x cleanup (single specks, pinholes) may differ in a few cells
    CHECK(cover_bad * 500 < cells && colour_bad == 0,
          "HD cell centres differ from 1x: coverage %ld, colour %ld of %ld cells", cover_bad, colour_bad, cells);

    // 2. a root move of k/S cells shifts the HD frame by exactly k pixels
    int shift_bad = 0;
    for (int S : {4, 8}) {
        Features f = rig_features(View::Side, 0);
        f.texture = Texture::Organic;
        const SpriteModel& m = pipe.build(17, Params{}, f);
        HdSpec spec;
        spec.scale = S;
        hd.prepare(m, spec);
        AnimSpec as;
        as.style = AnimStyle::Idle;
        anim.setup(m, as);
        anim.pose(2, pose);
        hd.render(m, pose, anim.canvas(), hi);
        for (int k = 1; k <= 3; ++k) {
            FramePose moved = pose;
            moved.rig.root_du += static_cast<double>(k) / S;
            moved.rig.root_dy -= static_cast<double>(k) / S;
            hd.render(m, moved, anim.canvas(), hi2);
            for (int y = k; y < hi.height; ++y)
                for (int x = 0; x + k < hi.width; ++x) shift_bad += hi.get(x, y) != hi2.get(x + k, y - k);
        }
    }
    CHECK(shift_bad == 0, "HD skin: a k/S move is not an exact k-pixel shift (%d pixels)", shift_bad);

    // 3. symmetry (front views), periodicity and palette in HD
    long asym = 0, opaque = 0;
    int period_bad = 0, foreign = 0;
    std::vector<ClipSpec> clips;
    parse_clips("idle,walk,jump", clips);
    for (int s = 0; s < 6; ++s) {
        Features f = rig_features(s % 2 ? View::Front : View::Side, s);
        f.light = Light::Top;
        f.texture = Texture::Organic;
        const SpriteModel& m = pipe.build(400 + s, Params{}, f);
        HdSpec spec;
        spec.scale = 4;
        spec.aa = s % 3 == 0;
        hd.prepare(m, spec);
        std::vector<uint32_t> pal;
        m.palette(pal);
        const Canvas cv = canvas_for_clips(clips, AnimSpec{}, m.width, m.height);
        for (const ClipSpec& c : clips) {
            anim.setup_clip(m, c, AnimSpec{}, cv);
            for (int fr = 0; fr < anim.frames(); fr += 3) {
                anim.pose(fr, pose);
                hd.render(m, pose, cv, hi);
                if (c.kind != ClipKind::Jump) {
                    anim.pose(fr + anim.frames(), pose);
                    hd.render(m, pose, cv, hi2);
                    period_bad += hi.rgba != hi2.rgba;
                }
                for (int y = 0; y < hi.height; ++y)
                    for (int x = 0; x < hi.width; ++x) {
                        const uint32_t col = hi.get(x, y);
                        if (!(col >> 24)) continue;
                        ++opaque;
                        foreign += !std::binary_search(pal.begin(), pal.end(), col | 0xFF000000u);
                        if (m.rig.symmetric && c.kind == ClipKind::Jump)
                            asym += hi.pixel(hi.width - 1 - x, y)[3] != hi.pixel(x, y)[3];
                    }
            }
        }
    }
    CHECK(period_bad == 0, "HD skin frames not periodic (%d)", period_bad);
    CHECK(asym == 0, "HD front views not mirror symmetric (%ld of %ld pixels)", asym, opaque);
    CHECK(foreign == 0, "HD skins used %d pixels outside the model palette", foreign);
}

TEST_SUITE(rig_texture) {
    SpritePipeline pipe;
    Raster1x raster;
    Image a, b;
    // 1. the organic silhouette keeps the clean area (within 10%)
    int area_bad = 0, asym = 0;
    std::map<int, int> markings;
    for (int s = 0; s < 60; ++s) {
        Features f = rig_features(s % 2 ? View::Front : View::Side, s);
        f.texture = Texture::Clean;
        raster.render_still(pipe.build(500 + s, Params{}, f), a);
        f.texture = Texture::Organic;
        const SpriteModel& m = pipe.build(500 + s, Params{}, f);
        ++markings[static_cast<int>(m.rig.tex.markings)];
        raster.render_still(m, b);
        long na = 0, nb = 0;
        for (std::size_t i = 3; i < a.rgba.size(); i += 4) {
            na += a.rgba[i] != 0;
            nb += b.rgba[i] != 0;
        }
        area_bad += std::labs(na - nb) * 10 > na;
        if (m.rig.symmetric) asym += asym_alpha(b) + (f.light == Light::Top ? asym_rgba(b) : 0);
    }
    CHECK(area_bad == 0, "%d organic silhouettes differ from clean by more than 10%%", area_bad);
    CHECK(asym == 0, "organic front views not symmetric (%d pixels)", asym);
    CHECK(markings.size() >= 3, "only %zu kinds of markings in 60 seeds", markings.size());

    // 2. the texture moves with the bones: a rest point carried by its bone
    //    keeps its texture coordinates
    int moved_bad = 0, checked = 0;
    std::mt19937_64 rng(3);
    std::uniform_real_distribution<double> ang(-0.08, 0.08);
    SkinField field;
    for (int s = 0; s < 20; ++s) {
        Features f = rig_features(View::Side, s);
        f.texture = Texture::Organic;
        const SpriteModel& m = pipe.build(600 + s, Params{}, f);
        const Rig& r = m.rig;
        RigPose p;
        p.angle.assign(r.bones.size(), 0.0);
        for (double& x : p.angle) x = ang(rng);
        rig_fk(r, p);
        for (const Flesh& fl : r.flesh) {
            if (fl.thin || fl.interior || fl.kind != Flesh::Ellipse) continue;
            // the ellipse centre: rest and posed positions
            const BoneXf &R = r.rest[fl.bone], &P = p.world[fl.bone];
            const double t = fl.t0 * R.len, tp = fl.t0 * P.len;
            const double ru = R.u + t * R.c - fl.off * R.s, ry = R.y + t * R.s + fl.off * R.c;
            const double pu = P.u + tp * P.c - fl.off * P.s, py = P.y + tp * P.s + fl.off * P.c;
            field.pose(r, p, r.groups[fl.group].layer);
            SkinSample smp;
            field.sample(pu, py, smp);
            if (smp.d > -0.5 * std::min(fl.r0, fl.r1)) continue;  // another primitive may dominate
            ++checked;
            moved_bad += std::fabs(smp.ru - ru) > 1e-6 || std::fabs(smp.ry - ry) > 1e-6;
        }
    }
    // (where another bone's flesh dominates, its coordinates are used: stocky
    // builds overlap more)
    CHECK(checked > 20 && moved_bad * 10 < checked, "texture coordinates do not follow the bones (%d of %d)",
          moved_bad, checked);
}

namespace {

const GoldenEntry kRigHdGolden[] = {
#include "golden_rig_hd.inc"
    {nullptr, 0}};

}  // namespace

// Regenerate deliberately with: spritegen_tests golden_rig_hd --print
TEST_SUITE(golden_rig_hd) {
    Exporter ex;
    ExportOutput out;
    std::vector<std::pair<std::string, uint64_t>> got;
    for (uint64_t s : {5ULL, 9ULL})
        for (int v = 0; v < 3; ++v) {
            ExportSpec spec;
            parse_clips("idle,attack", spec.clips);
            const RigCase rc = rig_case(v == 0 ? 0 : (v == 1 ? 3 : 4));
            spec.features = rig_features(rc.view, v, rc.body);
            spec.features.texture = Texture::Organic;
            spec.filter = Filter::Hd;
            spec.scale = 3;
            spec.hd.aa = v == 2;
            ex.run(s, spec, out, false);
            got.push_back({"v" + std::to_string(v) + "/s" + std::to_string(s), out.digest});
        }
    if (sgtest::print_mode()) {
        for (const auto& [id, h] : got) std::printf("    {\"%s\", 0x%016" PRIx64 "ULL},\n", id.c_str(), h);
        return;
    }
    std::map<std::string, uint64_t> t;
    for (const GoldenEntry* e = kRigHdGolden; e->id; ++e) t[e->id] = e->hash;
    CHECK(t.size() == got.size(), "golden_rig_hd has %zu entries, computed %zu", t.size(), got.size());
    for (const auto& [id, h] : got) {
        const auto it = t.find(id);
        CHECK(it != t.end() && it->second == h, "HD rig output changed: %s", id.c_str());
    }
}

// Variety and robustness of every archetype: enough variants, and a fuzz
// over seeds, views and sprite sizes (no NaN, the rest pose fits the box).
TEST_SUITE(rig_variety) {
    SpritePipeline pipe;
    Raster1x raster;
    Image img;
    const BodyPlan kTypes[] = {BodyPlan::Humanoid, BodyPlan::Quadruped, BodyPlan::Serpent, BodyPlan::Fish,
                               BodyPlan::Bird,     BodyPlan::Plant,     BodyPlan::Spider, BodyPlan::Freeform};
    int few = 0, nan = 0, outside = 0, fallback = 0, builds = 0;
    std::mt19937_64 rng(11);
    for (BodyPlan type : kTypes) {
        std::map<int, int> variants;
        for (int s = 0; s < 100; ++s) {
            Features f = rig_features(View::Auto, s, type);
            ++variants[pipe.build(9000 + s, Params{}, f).rig.variant];
        }
        few += variants.size() < 3;
        for (View v : {View::Side, View::Front, View::Top}) {
            Archetype a;
            body_archetype(type, a);
            if (!supports_view(a, v)) continue;
            for (int s = 0; s < 500; ++s) {
                const int W = 20 + static_cast<int>(rng() % 45), H = 20 + static_cast<int>(rng() % 45);
                Features f = rig_features(v, s, type);
                f.texture = s % 2 ? Texture::Organic : Texture::Clean;
                const SpriteModel& m = pipe.build(20000 + s, Params{W, H, 12, true}, f);
                ++builds;
                if (m.rig.empty()) {
                    ++fallback;
                    continue;
                }
                RigPose p;
                rig_fk(m.rig, p);
                for (const BoneXf& b : p.world) nan += !std::isfinite(b.u) || !std::isfinite(b.y) || !std::isfinite(b.c);
                raster.render_still(m, img);
                for (int y = 0; y < img.height; ++y)
                    for (int x = 0; x < img.width; ++x) nan += img.pixel(x, y)[3] != 0 && img.pixel(x, y)[3] != 255;
                // the still canvas is the sprite box plus a 1-cell frame
                outside += img.width != W + 2 || img.height != H + 2;
            }
        }
    }
    CHECK(few == 0, "%d archetypes have fewer than 3 variants in 100 seeds", few);
    CHECK(nan == 0 && fallback == 0, "fuzz: %d NaN / bad pixels, %d fallbacks in %d builds", nan, fallback, builds);
    CHECK(outside == 0, "fuzz: %d stills have the wrong canvas", outside);
    // the rig pick follows its weights (humanoid .17, quadruped .17, serpent
    // .08, fish .08, bird .12, plant .08, spider .12, freeform .18)
    std::map<BodyPlan, int> picks;
    for (uint64_t s = 0; s < 4000; ++s) ++picks[resolve_body(BodyPlan::Rig, s)];
    CHECK(picks.size() == 8 && picks[BodyPlan::Humanoid] > 580 && picks[BodyPlan::Serpent] < 420 &&
              picks[BodyPlan::Bird] > 380 && picks[BodyPlan::Freeform] > 620,
          "rig picks off: %zu kinds", picks.size());
    int any_ca = 0;
    for (uint64_t s = 0; s < 1000; ++s) any_ca += resolve_body(BodyPlan::Any, s) == BodyPlan::Random;
    CHECK(any_ca > 300 && any_ca < 500, "any picks the automaton %d of 1000 times", any_ca);
}
