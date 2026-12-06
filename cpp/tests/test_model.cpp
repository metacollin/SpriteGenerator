// SpriteModel export and the model renderer.
#include <algorithm>

#include "check.hpp"
#include "spritegen/generator.hpp"
#include "spritegen/model.hpp"
#include "spritegen/render.hpp"

using namespace spritegen;

TEST_SUITE(model_identity) {
    SpriteGenerator gen;
    SpriteModel model;
    Raster1x raster;
    Image a, b;
    const int sizes[][2] = {{45, 45}, {10, 10}, {128, 128}, {33, 17}, {1, 1}};
    for (const auto& sz : sizes) {
        const int seeds = sz[0] == 128 ? 200 : 2000;
        for (int outline = 0; outline < 2; ++outline) {
            int bad = 0;
            for (int s = 0; s < seeds; ++s) {
                gen.generate(static_cast<uint64_t>(s) * 104729u + 17u, Params{sz[0], sz[1], 12, outline != 0});
                gen.render(a);
                gen.export_model(model);
                raster.render_still(model, b);
                bad += a.rgba != b.rgba || a.width != b.width || a.height != b.height;
            }
            CHECK(bad == 0, "%dx%d outline=%d: model render differs from classic render in %d of %d", sz[0], sz[1],
                  outline, bad, seeds);
        }
    }
}

TEST_SUITE(model_relations) {
    SpriteGenerator gen;
    SpriteModel m;
    int missing_twin = 0, bad_twin = 0, bad_parent = 0, bad_label = 0, no_main = 0;
    for (int s = 0; s < 3000; ++s) {
        gen.generate(static_cast<uint64_t>(s), Params{s % 3 == 0 ? 33 : 45, 45, 12, true});
        gen.export_model(m);
        if (!m.parts.empty() && m.main_body < 0) ++no_main;
        for (std::size_t i = 0; i < m.parts.size(); ++i) {
            const Part& p = m.parts[i];
            for (const ModelCell& c : p.cells) bad_label += m.label_at(c.x, c.y) != static_cast<int>(i);
            // the classic map is mirror symmetric, so every part has a twin
            if (p.twin < 0) {
                ++missing_twin;
                continue;
            }
            const Part& t = m.parts[p.twin];
            bad_twin += t.twin != static_cast<int>(i);
            for (const ModelCell& c : p.cells) bad_twin += m.label_at(m.width - 1 - c.x, c.y) != p.twin;
            if (p.kind == PartKind::Hole)
                bad_parent += p.parent < 0 || m.parts[p.parent].kind != PartKind::Body;
        }
    }
    CHECK(missing_twin == 0, "%d parts without twin", missing_twin);
    CHECK(bad_twin == 0, "%d twin inconsistencies", bad_twin);
    CHECK(bad_parent == 0, "%d holes without a body parent", bad_parent);
    CHECK(bad_label == 0, "%d label mismatches", bad_label);
    CHECK(no_main == 0, "%d models without main body", no_main);
}

// GenHooks never change the classic random stream: names, palettes and noise
// seeds stay identical whatever the hooks do to the shape.
TEST_SUITE(genhooks) {
    SpriteGenerator a, b;
    SpriteModel ma, mb;
    std::vector<float> prob;
    int stream_diff = 0, shape_diff = 0, cleared_parts = 0;
    for (int s = 0; s < 500; ++s) {
        const Params p{s % 2 ? 45 : 32, 40, 12, true};
        const int half = (p.width + 1) / 2;
        prob.assign(static_cast<std::size_t>(half) * p.height, 0.0f);
        for (int y = 0; y < p.height; ++y)
            for (int x = 0; x < half; ++x)  // a disc
                prob[static_cast<std::size_t>(y) * half + x] =
                    ((half - x) * (half - x) + (y - 20) * (y - 20) < 150) ? 0.85f : 0.1f;
        GenHooks hooks;
        hooks.fill_prob = prob.data();
        hooks.ca_steps = 3 + s % 3;
        a.generate(s, p);
        b.generate(s, p, &hooks);
        a.export_model(ma);
        b.export_model(mb);
        bool same = a.name() == b.name() && ma.classic.noise_seed[0] == mb.classic.noise_seed[0] &&
                    ma.classic.noise_seed[1] == mb.classic.noise_seed[1];
        for (std::size_t k = 0; k < ma.classic.scheme.size(); ++k)
            same &= ma.classic.scheme[k].r == mb.classic.scheme[k].r && ma.classic.scheme[k].b == mb.classic.scheme[k].b;
        stream_diff += !same;
        shape_diff += a.cell_map() != b.cell_map();

        // post-CA hook: clearing the map leaves nothing to draw
        GenHooks clear;
        clear.post_ca = [](void*, uint8_t* map, int pitch, int w, int h) {
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x) map[(y + 1) * pitch + (x + 1)] = 0;
        };
        b.generate(s, p, &clear);
        b.export_model(mb);
        for (const Part& part : mb.parts) cleared_parts += part.kind == PartKind::Body;
        stream_diff += b.name() != a.name();
    }
    CHECK(stream_diff == 0, "hooks changed the classic random stream in %d cases", stream_diff);
    CHECK(shape_diff > 450, "fill_prob had no visible effect (%d of 500 differ)", shape_diff);
    CHECK(cleared_parts == 0, "post_ca clear left %d body parts", cleared_parts);
}

#include "spritegen/pipeline.hpp"

// A reused pipeline must not leak state from the previous sprite into the
// next one (this happened once with palette ramps): every feature
// combination must give the same result as a fresh pipeline.
TEST_SUITE(model_reuse) {
    std::vector<Features> variants(6);
    variants[1].style = Style::Enhanced;
    variants[2].outline = OutlineStyle::Selective;
    variants[3].eyes = EyeMode::Auto;
    variants[4].style = Style::Enhanced;
    variants[4].eyes = EyeMode::Auto;
    variants[4].body = BodyPlan::Random;
    variants[4].appendages = true;
    variants[5].eyes = EyeMode::None;
    variants[5].body = BodyPlan::Flyer;
    SpritePipeline reused;
    Raster1x raster;
    Image a, b;
    int bad = 0;
    for (std::size_t vi = 0; vi < variants.size(); ++vi) {
        for (int s = 0; s < 40; ++s) {
            // build something else first, with another feature set
            reused.build(1000 + s, Params{}, variants[(vi + 1 + s) % variants.size()]);
            raster.render_still(reused.build(s, Params{}, variants[vi]), a);
            SpritePipeline fresh;
            raster.render_still(fresh.build(s, Params{}, variants[vi]), b);
            bad += a.rgba != b.rgba;
        }
    }
    CHECK(bad == 0, "reused pipeline differs from a fresh one in %d cases", bad);
}
