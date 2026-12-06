// Body plans and the wiggle animation.
#include <cinttypes>
#include <cmath>
#include <map>

#include "check.hpp"
#include "spritegen/anatomy.hpp"
#include "spritegen/animation.hpp"
#include "spritegen/detmath.hpp"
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

const BodyPlan kPlans[] = {BodyPlan::Blob, BodyPlan::Jelly, BodyPlan::Beast, BodyPlan::Insect, BodyPlan::Flyer};

}  // namespace

TEST_SUITE(bodyplan) {
    SpritePipeline pipe;
    SpriteModel classic;
    SpriteGenerator gen;
    for (BodyPlan plan : kPlans) {
        int stream = 0, asym = 0, joined = 0, bridged = 0, wings_bad = 0;
        double filled = 0, core = 0;
        for (int s = 0; s < 200; ++s) {
            Features f;
            f.body = plan;
            const Params p{s % 4 ? 45 : 36, s % 3 ? 45 : 50, 12, true};
            const SpriteModel& m = pipe.build(s, p, f);
            gen.generate(s, p);
            gen.export_model(classic);
            // the classic random stream is untouched: same name, palettes, noise
            bool same = m.name == classic.name && m.classic.noise_seed[0] == classic.classic.noise_seed[0] &&
                        m.classic.noise_seed[1] == classic.classic.noise_seed[1];
            for (std::size_t k = 0; k < classic.classic.scheme.size(); ++k)
                same &= m.classic.scheme[k].g == classic.classic.scheme[k].g;
            stream += !same;
            // shape: symmetric map, and the plan's core is filled
            BodyPlanData d;
            make_body_plan(plan, s, p.width, p.height, d);
            for (int y = 0; y < p.height; ++y)
                for (int x = 0; x < p.width; ++x) {
                    const bool on = m.label_at(x, y) >= 0 && m.parts[m.label_at(x, y)].kind == PartKind::Body;
                    const bool mir = m.label_at(p.width - 1 - x, y) >= 0 &&
                                     m.parts[m.label_at(p.width - 1 - x, y)].kind == PartKind::Body;
                    asym += on != mir;
                    if (body_plan_shape(d, x, y) >= 0.999) {
                        core += 1;
                        filled += m.label_at(x, y) >= 0;  // body or enclosed hole
                    }
                }
            if (d.bridge) {
                ++bridged;
                const int mx = (p.width - 1) / 2;
                const int a = m.label_at(mx, static_cast<int>(d.head_y + 0.5));
                const int b = m.label_at(mx, static_cast<int>(d.torso_y + 0.5));
                joined += a >= 0 && a == b;
            }
            if (plan == BodyPlan::Flyer) {
                int wings = 0;
                for (const Part& part : m.parts) wings += part.kind == PartKind::Wing;
                wings_bad += wings != 2;
            }
        }
        CHECK(stream == 0, "%s: body plan changed the classic random stream (%d)", body_name(plan), stream);
        CHECK(asym == 0, "%s: asymmetric body cells (%d)", body_name(plan), asym);
        CHECK(filled >= 0.85 * core, "%s: only %.1f%% of the plan's core is filled", body_name(plan),
              100.0 * filled / core);
        CHECK(!bridged || joined * 100 >= bridged * 95, "%s: head and torso joined in %d of %d", body_name(plan),
              joined, bridged);
        CHECK(wings_bad == 0, "%s: %d sprites without exactly two wings", body_name(plan), wings_bad);
        std::fprintf(stderr, "  %-6s core filled %.1f%%, head/torso joined %d/%d\n", body_name(plan),
                     100.0 * filled / std::max(1.0, core), joined, bridged);
    }
    // small sprites fall back to the classic generator
    BodyPlanData d;
    CHECK(!make_body_plan(BodyPlan::Beast, 1, 10, 10, d), "body plans need at least 12 cells");
}

TEST_SUITE(anim_wiggle) {
    SpritePipeline pipe;
    Animator anim, anim2;
    Raster1x raster;
    FramePose pose;
    Image a, b;
    int asym = 0, period = 0, inbetween = 0, total = 0;
    for (int s = 0; s < 120; ++s) {
        Features f;
        f.body = s % 2 ? BodyPlan::Jelly : BodyPlan::Blob;
        f.eyes = EyeMode::Auto;
        f.style = Style::Enhanced;
        f.light = Light::Top;
        const SpriteModel& m = pipe.build(s, Params{}, f);
        AnimSpec spec;
        spec.style = AnimStyle::Wiggle;
        spec.frames = 12;
        spec.cycles = 1;
        spec.glance = false;
        spec.blink = false;  // blink timing is quantized to frames
        anim.setup(m, spec);
        AnimSpec spec2 = spec;  // twice the frames over the same time
        spec2.frames = 24;
        spec2.fps = 24;
        anim2.setup(m, spec2);
        for (int fr = 0; fr < 12; ++fr) {
            anim.pose(fr, pose);
            raster.render(m, pose, anim.canvas(), a);
            asym += !alpha_symmetric(a);
            anim.pose(fr + 12, pose);
            raster.render(m, pose, anim.canvas(), b);
            period += a.rgba != b.rgba;
            anim2.pose(2 * fr, pose);
            raster.render(m, pose, anim2.canvas(), b);
            inbetween += a.rgba != b.rgba;
            ++total;
        }
    }
    CHECK(asym == 0, "wiggle frames with asymmetric silhouette: %d of %d", asym, total);
    CHECK(period == 0, "wiggle frame f+F != f in %d cases", period);
    CHECK(inbetween == 0, "wiggle frame 2f of 2F != f of F in %d cases", inbetween);
}

namespace {

struct GoldenEntry {
    const char* id;
    uint64_t hash;
};

const GoldenEntry kAnatomyGolden[] = {
#include "golden_anatomy.inc"
    {nullptr, 0}};

}  // namespace

// Frozen hashes of body plans (stills + natural animation).
// Regenerate deliberately with: spritegen_tests golden_anatomy --print
TEST_SUITE(golden_anatomy) {
    SpritePipeline pipe;
    Animator anim;
    Raster1x raster;
    FramePose pose;
    Image img;
    std::vector<std::pair<std::string, uint64_t>> got;
    for (int app = 0; app < 2; ++app)
    for (BodyPlan plan : kPlans)
        for (uint64_t s : {0ULL, 5ULL, 300ULL, 4242ULL}) {
            Features f;
            f.body = plan;
            f.style = Style::Enhanced;
            f.eyes = EyeMode::Auto;
            f.appendages = app != 0;
            const SpriteModel& m = pipe.build(s, Params{}, f);
            raster.render_still(m, img);
            uint64_t h = image_hash(img);
            AnimSpec spec;
            spec.style = AnimStyle::Auto;
            anim.setup(m, spec);
            for (int fr = 0; fr < anim.frames(); ++fr) {
                anim.pose(fr, pose);
                raster.render(m, pose, anim.canvas(), img);
                h = sgtest::fnv64(&h, 8, image_hash(img));
            }
            got.push_back({std::string(body_name(plan)) + (app ? "+limbs" : "") + "/s" + std::to_string(s), h});
        }
    if (sgtest::print_mode()) {
        for (const auto& [id, h] : got) std::printf("    {\"%s\", 0x%016" PRIx64 "ULL},\n", id.c_str(), h);
        return;
    }
    std::map<std::string, uint64_t> t;
    for (const GoldenEntry* e = kAnatomyGolden; e->id; ++e) t[e->id] = e->hash;
    CHECK(t.size() == got.size(), "golden_anatomy has %zu entries, computed %zu", t.size(), got.size());
    int bad = 0;
    for (const auto& [id, h] : got) {
        const auto it = t.find(id);
        if ((it == t.end() || it->second != h) && ++bad <= 10) CHECK(false, "anatomy output changed: %s", id.c_str());
    }
}

TEST_SUITE(appendages) {
    // two-bone IK reaches reachable targets and keeps segment lengths
    int ik_bad = 0;
    for (int i = 0; i < 2000; ++i) {
        const double l1 = 2 + (i % 7), l2 = 1.5 + (i % 5);
        const double ang = i * 0.618, reach = (std::fabs(l1 - l2) + 0.1) + std::fmod(i * 0.37, l1 + l2 - std::fabs(l1 - l2) - 0.2);
        const double fu = 3 + reach * std::cos(ang), fy = 2 + reach * std::sin(ang);
        double a1, a2;
        solve_two_bone(3, 2, fu, fy, l1, l2, (i % 2) ? 1.0 : -1.0, a1, a2);
        const double ku = 3 + l1 * detmath::cos_turns(a1), ky = 2 + l1 * detmath::sin_turns(a1);
        const double eu = ku + l2 * detmath::cos_turns(a2), ey = ky + l2 * detmath::sin_turns(a2);
        ik_bad += std::hypot(eu - fu, ey - fy) > 0.01;
    }
    CHECK(ik_bad == 0, "IK missed the target in %d cases", ik_bad);

    SpritePipeline pipe;
    Animator anim;
    Raster1x raster;
    FramePose pose;
    std::vector<ChainCell> cells;
    Image a, b;
    int roots_bad = 0, split = 0, outside = 0, mirror_bad = 0, frames = 0, chains_total = 0;
    for (BodyPlan plan : kPlans) {
        for (int s = 0; s < 40; ++s) {
            Features f;
            f.body = plan;
            f.appendages = true;
            f.style = Style::Enhanced;
            f.light = Light::Top;
            const SpriteModel& m = pipe.build(s, Params{}, f);
            chains_total += static_cast<int>(m.chains.size());
            for (const ChainDesc& c : m.chains) {
                const int rx = static_cast<int>(std::lround(c.root_u + (m.width - 1) * 0.5));
                const int x = c.side > 0 ? m.width - 1 - rx : rx;
                roots_bad += m.label_at(x, static_cast<int>(std::lround(c.root_y))) != c.parent;
            }
            AnimSpec spec;
            spec.style = AnimStyle::Auto;
            spec.frames = 12;
            spec.cycles = 1;
            spec.blink = spec.glance = false;
            anim.setup(m, spec);
            const Canvas& cv = anim.canvas();
            for (int fr = 0; fr < 12; ++fr) {
                anim.pose(fr, pose);
                for (std::size_t ci = 0; ci < m.chains.size(); ++ci) {
                    rasterize_chain(m, m.chains[ci], pose.chains[ci], cells);
                    // one 8-connected piece
                    std::vector<int> seen(cells.size(), 0);
                    std::vector<int> stack = {0};
                    if (!cells.empty()) seen[0] = 1;
                    int reached = cells.empty() ? 0 : 1;
                    while (!stack.empty()) {
                        const int k = stack.back();
                        stack.pop_back();
                        for (std::size_t q = 0; q < cells.size(); ++q)
                            if (!seen[q] && std::abs(cells[q].x - cells[k].x) <= 1 && std::abs(cells[q].y - cells[k].y) <= 1) {
                                seen[q] = 1;
                                ++reached;
                                stack.push_back(static_cast<int>(q));
                            }
                    }
                    split += reached != static_cast<int>(cells.size());
                    for (const ChainCell& c : cells)
                        outside += c.x + cv.ox < 0 || c.y + cv.oy < 0 || c.x + cv.ox >= cv.w || c.y + cv.oy >= cv.h;
                }
                // alternating gaits: half a cycle later the sprite is mirrored
                if ((anim.style() == AnimStyle::Walk) && fr < 6) {
                    raster.render(m, pose, cv, a);
                    anim.pose(fr + 6, pose);
                    raster.render(m, pose, cv, b);
                    for (int y = 0; y < a.height; ++y)
                        for (int x = 0; x < a.width; ++x)
                            mirror_bad += a.pixel(x, y)[3] != b.pixel(a.width - 1 - x, y)[3];
                }
                ++frames;
            }
        }
    }
    CHECK(chains_total > 300 && frames > 1000, "only %d chains / %d frames checked", chains_total, frames);
    CHECK(roots_bad == 0, "%d chain roots outside their parent", roots_bad);
    CHECK(split == 0, "%d chain rasterizations are not one connected piece", split);
    CHECK(outside == 0, "%d chain cells outside the canvas", outside);
    CHECK(mirror_bad == 0, "walk: frame t+1/2 is not the mirror of frame t (%d pixels)", mirror_bad);
}
