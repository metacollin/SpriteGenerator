// Pixel-art magnification filters.
#include <algorithm>
#include <random>
#include <set>

#include "check.hpp"
#include "spritegen/generator.hpp"
#include "spritegen/upscale.hpp"

using namespace spritegen;

namespace {

Image flip_x(const Image& a) {
    Image b;
    b.resize(a.width, a.height);
    for (int y = 0; y < a.height; ++y)
        for (int x = 0; x < a.width; ++x) b.set(a.width - 1 - x, y, a.get(x, y));
    return b;
}
Image flip_y(const Image& a) {
    Image b;
    b.resize(a.width, a.height);
    for (int y = 0; y < a.height; ++y)
        for (int x = 0; x < a.width; ++x) b.set(x, a.height - 1 - y, a.get(x, y));
    return b;
}
Image transpose(const Image& a) {
    Image b;
    b.resize(a.height, a.width);
    for (int y = 0; y < a.height; ++y)
        for (int x = 0; x < a.width; ++x) b.set(y, x, a.get(x, y));
    return b;
}
std::set<uint32_t> colors(const Image& a) {
    std::set<uint32_t> s;
    for (int y = 0; y < a.height; ++y)
        for (int x = 0; x < a.width; ++x) s.insert(a.get(x, y));
    return s;
}

}  // namespace

TEST_SUITE(upscale) {
    SpriteGenerator gen;
    std::vector<Image> inputs;
    for (int s = 0; s < 60; ++s) {
        Image img;
        gen.generate(s, Params{s % 2 ? 45 : 20, s % 3 ? 45 : 30, 12, s % 5 != 0});
        gen.render(img);
        inputs.push_back(img);
    }
    // random few-colour images exercise unusual patterns
    std::mt19937 rng(9);
    for (int k = 0; k < 40; ++k) {
        Image img;
        img.resize(3 + rng() % 30, 3 + rng() % 30);
        const uint32_t pal[4] = {0, 0xFF000000u, 0xFFFFFFFFu, 0xFF2040C0u};
        for (int y = 0; y < img.height; ++y)
            for (int x = 0; x < img.width; ++x) img.set(x, y, pal[rng() % (2 + k % 3)]);
        inputs.push_back(img);
    }

    int new_colors = 0, epx_sym = 0, s3_sym = 0, mmpx_flipx = 0, mmpx_flipy = 0, mmpx_tr = 0;
    for (const Image& in : inputs) {
        Image a, b, c;
        std::set<uint32_t> allowed = colors(in);
        allowed.insert(0);
        for (Filter f : {Filter::Epx, Filter::Scale3x, Filter::Mmpx}) {
            upscale_filtered(in, f, f == Filter::Scale3x ? 3 : 2, a);
            for (uint32_t col : colors(a)) new_colors += !allowed.count(col);
        }
        // symmetric rule sets commute with mirroring and transposition
        scale2x(in, a);
        scale2x(flip_x(in), b);
        epx_sym += flip_x(a).rgba != b.rgba;
        scale2x(transpose(in), b);
        epx_sym += transpose(a).rgba != b.rgba;
        scale3x(in, a);
        scale3x(flip_y(in), b);
        s3_sym += flip_y(a).rgba != b.rgba;
        scale3x(transpose(in), b);
        s3_sym += transpose(a).rgba != b.rgba;
        mmpx2x(in, a);
        mmpx2x(flip_x(in), b);
        mmpx_flipx += flip_x(a).rgba != b.rgba;
        mmpx2x(flip_y(in), b);
        mmpx_flipy += flip_y(a).rgba != b.rgba;
        mmpx2x(transpose(in), b);
        mmpx_tr += transpose(a).rgba != b.rgba;
    }
    CHECK(new_colors == 0, "filters introduced %d new colours", new_colors);
    CHECK(epx_sym == 0, "Scale2x not mirror/transpose symmetric in %d cases", epx_sym);
    CHECK(s3_sym == 0, "Scale3x not mirror/transpose symmetric in %d cases", s3_sym);
    // MMPX's later rules copy earlier results in a fixed order, so mirror
    // symmetry is not guaranteed by construction; report how often it holds.
    std::fprintf(stderr, "  MMPX asymmetric results in %zu images: flip-x %d, flip-y %d, transpose %d\n",
                 inputs.size(), mmpx_flipx, mmpx_flipy, mmpx_tr);

    // uniform images and isolated pixels stay nearest-neighbour
    Image u;
    u.resize(6, 5);
    for (int y = 0; y < 5; ++y)
        for (int x = 0; x < 6; ++x) u.set(x, y, 0xFF336699u);
    for (Filter f : {Filter::Epx, Filter::Scale3x, Filter::Mmpx}) {
        Image a;
        const int k = f == Filter::Scale3x ? 3 : 2;
        upscale_filtered(u, f, k, a);
        const Image n = upscale(u, k);
        // away from the border (outside counts as transparent, so EPX rounds
        // the image corners)
        bool same = true;
        for (int y = k; y < a.height - k; ++y)
            for (int x = k; x < a.width - k; ++x) same &= a.get(x, y) == n.get(x, y);
        CHECK(same, "%s on a uniform image differs from nearest", filter_name(f));
    }
    {
        Image a;
        mmpx2x(u, a);  // MMPX treats transparency as background: no rounding at all
        CHECK(a.rgba == upscale(u, 2).rgba, "mmpx rounds an opaque rectangle");
    }
    Image dot;
    dot.resize(5, 5);
    dot.set(2, 2, 0xFF000000u);
    for (Filter f : {Filter::Epx, Filter::Mmpx}) {
        Image a;
        upscale_filtered(dot, f, 2, a);
        CHECK(a.rgba == upscale(dot, 2).rgba, "%s changes an isolated pixel", filter_name(f));
    }
    // MMPX on a 45-degree edge refines it to a clean 2x staircase: every
    // output row of the dark triangle grows by exactly one pixel
    Image tri;
    tri.resize(12, 12);
    for (int y = 0; y < 12; ++y)
        for (int x = 0; x <= y; ++x) tri.set(x, y, 0xFF000000u);
    Image m;
    mmpx2x(tri, m);
    bool stair = true;
    for (int y = 4; y < 20; ++y) {
        int run = 0;
        while (run < m.width && m.get(run, y) == 0xFF000000u) ++run;
        int prev = 0;
        while (prev < m.width && m.get(prev, y - 1) == 0xFF000000u) ++prev;
        stair &= run == prev + 1;
    }
    CHECK(stair, "MMPX does not refine a 45-degree edge into a 1-pixel staircase");
    // factors: 4 = 2*2, 6 = 2*3, 5 = nearest
    Image a;
    CHECK(upscale_filtered(inputs[0], Filter::Mmpx, 4, a) && a.width == inputs[0].width * 4, "mmpx x4");
    CHECK(upscale_filtered(inputs[0], Filter::Epx, 6, a) && a.width == inputs[0].width * 6, "epx x6");
    CHECK(upscale_filtered(inputs[0], Filter::Mmpx, 5, a) && a.rgba == upscale(inputs[0], 5).rgba, "x5 nearest");
}
