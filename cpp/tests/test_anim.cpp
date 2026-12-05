// Animation framework: exact time model, classic bob parity, symmetry.
#include <cmath>

#include "check.hpp"
#include "spritegen/animation.hpp"
#include "spritegen/detmath.hpp"
#include "spritegen/export.hpp"
#include "spritegen/generator.hpp"
#include "spritegen/render.hpp"

using namespace spritegen;

namespace {

bool alpha_symmetric(const Image& img) {
    for (int y = 0; y < img.height; ++y)
        for (int x = 0; x < img.width; ++x)
            if (img.pixel(x, y)[3] != img.pixel(img.width - 1 - x, y)[3]) return false;
    return true;
}

}  // namespace

TEST_SUITE(anim_bob) {
    // the original bob animation through the model renderer
    SpriteGenerator gen;
    SpriteModel m;
    Animator anim;
    Raster1x raster;
    FramePose pose;
    Image a, b;
    int bad = 0, total = 0;
    for (int s = 0; s < 300; ++s) {
        gen.generate(s * 31 + 5, Params{s % 3 ? 45 : 24, 45, 12, s % 7 != 0});
        gen.export_model(m);
        for (int frames : {2, 8, 13})
            for (float amp : {0.0f, 1.0f, 2.0f, 3.5f}) {
                AnimSpec spec;
                spec.style = AnimStyle::Bob;
                spec.frames = frames;
                spec.amplitude = amp;
                anim.setup(m, spec);
                for (int f = 0; f < frames; ++f) {
                    anim.pose(f, pose);
                    raster.render(m, pose, anim.canvas(), a);
                    gen.render_frame(b, f, frames, amp);
                    bad += a.rgba != b.rgba || a.width != b.width || a.height != b.height;
                    ++total;
                }
            }
    }
    CHECK(bad == 0, "bob via the model renderer differs from render_frame in %d of %d frames", bad, total);
}

TEST_SUITE(anim_clock) {
    // exact periodicity and exact in-between frames
    int bad = 0;
    for (int F : {1, 2, 3, 7, 12, 24, 60})
        for (int k : {1, 2, 3, 5})
            for (double phi : {0.0, 0.123, 0.5, 0.987}) {
                const Clock c(F, k), c2(2 * F, k), c3(3 * F, k);
                for (int f = 0; f < F; ++f) {
                    bad += c.sin(f, phi) != c.sin(f + F, phi);
                    bad += c.sin(f, phi) != c2.sin(2 * f, phi) || c.cos(f, phi) != c3.cos(3 * f, phi);
                    bad += c.sin(f, phi + 0.5) != -c.sin(f, phi);
                    bad += std::fabs(c.sin(f, phi) - std::sin(detmath::kTau * (static_cast<double>(k) * f / F + phi))) >
                           1e-3;
                }
            }
    CHECK(bad == 0, "clock identities violated %d times", bad);
}

TEST_SUITE(anim_float) {
    SpriteGenerator gen;
    SpriteModel m;
    Animator anim;
    Raster1x raster;
    FramePose pose;
    Image a, b, still;
    int asym = 0, period = 0, inbetween = 0, canvas_diff = 0, total = 0;
    Canvas first{};
    for (int s = 0; s < 200; ++s) {
        gen.generate(s, Params{});
        gen.export_model(m);
        AnimSpec spec;
        spec.style = AnimStyle::Float;
        spec.frames = 12;
        spec.cycles = 1;
        anim.setup(m, spec);
        if (s == 0) first = anim.canvas();
        canvas_diff += anim.canvas().w != first.w || anim.canvas().h != first.h;
        AnimSpec spec2 = spec;
        spec2.frames = 24;
        Animator anim2;
        anim2.setup(m, spec2);
        for (int f = 0; f < 12; ++f) {
            anim.pose(f, pose);
            raster.render(m, pose, anim.canvas(), a);
            asym += !alpha_symmetric(a);
            anim.pose(f + 12, pose);
            raster.render(m, pose, anim.canvas(), b);
            period += a.rgba != b.rgba;
            anim2.pose(2 * f, pose);
            raster.render(m, pose, anim2.canvas(), b);
            inbetween += a.rgba != b.rgba;
            ++total;
        }
    }
    CHECK(asym == 0, "float frames not symmetric in %d of %d", asym, total);
    CHECK(period == 0, "float frame f+F != frame f in %d cases", period);
    CHECK(inbetween == 0, "frame 2f of 2F != frame f of F in %d cases", inbetween);
    CHECK(canvas_diff == 0, "canvas size depends on the seed");
}

TEST_SUITE(exporter) {
    // the classic fast path produces exactly the original images
    Exporter ex;
    ExportOutput out;
    SpriteGenerator gen;
    Image img;
    int bad = 0;
    for (int s = 0; s < 100; ++s) {
        ExportSpec spec;
        spec.params = Params{45, 45, 12, s % 2 == 0};
        spec.scale = 1 + s % 3;
        spec.anim.frames = s % 4 == 0 ? 6 : 1;
        CHECK(spec.classic_fast_path(), "classic spec not on the fast path");
        ex.run(s, spec, out, true);
        gen.generate(s, spec.params);
        if (spec.anim.frames > 1)
            gen.render_strip(img, spec.anim.frames, spec.anim.amplitude);
        else
            gen.render(img);
        img = upscale(img, spec.scale);
        bad += out.tile.rgba != img.rgba || out.name != gen.name() || out.files.size() != 1;
        // the general path renders the same still
        spec.formats = kFmtPng | kFmtGif;
        spec.anim.frames = 1;
        CHECK(!spec.classic_fast_path(), "gif output must use the general path");
        ex.run(s, spec, out, true);
        bad += out.tile.rgba != upscale([&] {
                   Image i;
                   gen.render(i);
                   return i;
               }(), spec.scale).rgba;
        bad += out.files.size() != 2;
    }
    CHECK(bad == 0, "exporter differs from the classic renderer in %d cases", bad);
}
