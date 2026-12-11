// Tile generator: side-view materials in full colour (see materials.hpp).
#include "spritegen/tiles/materials.hpp"

#include <algorithm>

#include "spritegen/tiles/draw.hpp"

namespace spritegen::tiles {

// ================================================================= brick ==

namespace brick {
enum Ramps { kMortar, kRed, kOrange, kBurnt };
enum Kinds { kJoint, kFace };
const int kW = 16, kH = 8;  // one brick with its mortar
}  // namespace brick

Inks brick_inks(const Tint& t) {
    const double j = FeatureRng(t.seed, salt("brick_hue")).range(-5.0, 5.0);
    Inks k;
    if (t.biome == 0) {
        k.add(make_ramp(0.52, 0.030, 60));          // mortar
        k.add(make_ramp(0.560, 0.120, 33 + j));     // red clay
        k.add(make_ramp(0.620, 0.115, 48 + j));     // orange
        k.add(make_ramp(0.470, 0.085, 18 + j));     // burnt
    } else {
        k.add(make_ramp(0.47, 0.025, 50));
        k.add(make_ramp(0.500, 0.100, 25 + j));
        k.add(make_ramp(0.560, 0.095, 40 + j));
        k.add(make_ramp(0.420, 0.070, 10 + j));
    }
    return k;
}

Canvas draw_brick(Layout& L, const Where&) {
    using namespace brick;
    const int w = L.w(), h = L.h();
    const Grid noise = L.noise(2);
    // Large scale: weathering. Broad damp patches, one tone darker, that take
    // in whole groups of bricks.
    const Grid stain = L.blobs(3, life_rule("B4678/S35678"), 0.5, 30);
    Canvas c(w, h, Ink{kMortar, 2, kJoint}, L.wrap());
    const auto floor_div = [](int a, int b) { return (a >= 0 ? a : a - b + 1) / b; };
    const auto rnd = [&](int x, int y) -> int { return L.wrap() ? noise.get(x, y) : noise.open(x, y, 0); };
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const int row = floor_div(y, kH);
            const int shift = (row & 1) ? kW / 2 : 0;
            const int col = floor_div(x + shift, kW);
            const int bx = col * kW - shift, by = row * kH;  // the brick's top-left corner
            const int lx = x - bx, ly = y - by;              // position in the brick: 15 x 7, then mortar
            if (lx == kW - 1 || ly == kH - 1) {
                // mortar: darker in the bed under a course than in the upright joints
                c.set(x, y, Ink{kMortar, static_cast<uint8_t>(ly == kH - 1 ? 2 : 3), kJoint});
                continue;
            }
            const uint64_t id = L.box_id(1, bx, by, kW - 1, kH - 1);
            const int pick = static_cast<int>(id % 100);
            const uint8_t ramp = pick < 58 ? kRed : (pick < 86 ? kOrange : kBurnt);
            // one brick in five is a tone lighter, one in five a tone darker (the burnt ones are dark as they are)
            int tone = kMidTone + ((id >> 8) % 5 == 4 ? 1 : ((id >> 8) % 5 == 0 && ramp != kBurnt ? -1 : 0));
            // chipped corners: a pixel or two missing, where the corner's byte says so
            const bool left = lx == 0, right = lx == kW - 2, top = ly == 0, bottom = ly == kH - 2;
            if ((left || right) && (top || bottom)) {
                if (rnd(x, y) < 70) {
                    c.set(x, y, Ink{kMortar, 2, kJoint});
                    continue;
                }
            }
            // the face: lit along the top and left, shaded along the bottom and right
            if (top || (left && !bottom)) tone += 1;
            else if (bottom || right) tone -= 1;
            else {
                // pits: a darker pixel pair now and then, never two side by side
                const int r = rnd(x, y);
                if (r >= 247 && lx >= 2 && lx <= kW - 5) tone -= 1;
                else if (lx >= 3 && rnd(x - 1, y) >= 247) tone -= 1;
                else if (r < 5 && ly >= 2) tone += 1;
            }
            if ((L.wrap() ? stain.get(x, y) : stain.open(x, y)) != 0 && !top) tone -= 1;
            c.set(x, y, Ink{ramp, static_cast<uint8_t>(std::clamp(tone, 0, kTones - 1)), kFace});
        }
    return c;
}

}  // namespace spritegen::tiles
