// Tile generator: the palettes that a world can be painted in (see
// materials.hpp).
//
// Two worlds have their colours chosen one by one, ramp by ramp, in the
// material files. Every other palette is one of the two with its colours
// turned: for each stuff (grass, water, stone ...) it says what becomes of
// the colour that a ramp is built around, and the ramp is then built anew
// around the new colour. So the tones of a ramp keep their order and their
// drift of hue (shadows toward blue-violet, lights toward yellow) in every
// palette, and the things of one stuff keep their differences: the sunlit
// grass stays lighter than the grass in the cool patches, whatever colour
// the two have become.
//
// A style (see style.hpp) then turns the colours once more, family by family
// of stuffs, by less than a biome does: the biome stays what it is.
//
// What a biome does to each stuff is a record (see archetypes.hpp): the
// built-in biomes are read from a text, and one can write one's own.
#include <algorithm>
#include <cmath>

#include "archetypes_internal.hpp"
#include "materials_internal.hpp"
#include "spritegen/detmath.hpp"
#include "spritegen/tiles/core.hpp"
#include "spritegen/tiles/style.hpp"

namespace spritegen::tiles {

namespace {

const Look& look_of(const Tint& t) { return look_of_number(t.biome); }

// degrees, the short way round: in (-180, 180]
double turned(double d) {
    while (d > 180) d -= 360;
    while (d <= -180) d += 360;
    return d;
}

}  // namespace

int world_of(const Tint& t) { return look_of(t).biome->world; }

// What a biome does not say for itself is as in its world.
Plenty plenty_of(const Tint& t, std::string_view kind) {
    const Look& look = look_of(t);
    for (const Plenty& p : look.plenty)
        if (kind == p.kind) return p;
    for (const Plenty& p : look_of_number(look.biome->world).plenty)
        if (kind == p.kind) return p;
    return Plenty{"", 1.0, 0};
}

namespace {

// So much chroma of hue `tint_hue` mixed into a colour.
void tinted(double& chroma, double& hue, double tint, double tint_hue) {
    double sn, cs, tn, tc;
    detmath::sincos_sym(hue / 360.0, sn, cs);
    detmath::sincos_sym(tint_hue / 360.0, tn, tc);
    const double a = chroma * cs + tint * tc, b = chroma * sn + tint * tn;
    chroma = std::sqrt(a * a + b * b);
    if (chroma > 1e-9) hue = 360.0 * detmath::atan2_turns(b, a);
}

// The family of stuffs that a style recolours a stuff with; null for what
// keeps its colour in every style: the white of foam and petals, snow, the
// glow of lava.
const Recolour* family_of(const Style& st, Stuff stuff) {
    switch (stuff) {
        case Stuff::grass:
        case Stuff::moss:
        case Stuff::leaf: return &st.greens;
        case Stuff::earth:
        case Stuff::sand:
        case Stuff::litter:
        case Stuff::straw: return &st.soil;
        case Stuff::stone:
        case Stuff::gloom: return &st.stone;
        case Stuff::wood: return &st.wood;
        case Stuff::water:
        case Stuff::ice: return &st.water;
        case Stuff::brick: return &st.brick;
        case Stuff::metal: return &st.metal;
        case Stuff::rust: return &st.rust;
        case Stuff::dye: return &st.dye;
        case Stuff::bloom: return &st.bloom;
        default: return nullptr;
    }
}

// What a style does to a colour, after the biome: its family's turn of hue
// (a yellow flower or dye turns less: a little further it would be green or
// orange; so does grass that a biome has turned to gold), the mood of its
// light, its family's chroma, tint, lightness and contrast.
void restyle(const Style& st, Stuff stuff, double& L, double& chroma, double& hue, double& contrast) {
    const Recolour* f = family_of(st, stuff);
    if (!f) return;
    double turn = f->hue, mood = st.mood;
    if (stuff == Stuff::bloom || stuff == Stuff::dye) {
        const double from_yellow = std::fabs(turned(hue - 88));
        turn *= 0.3 + 0.7 * std::min(1.0, from_yellow / 60.0);
    } else if (f == &st.greens) {
        // greens that a biome has turned to gold or straw turn less, with the light as well: a little further they would be orange, or green again
        const double green = std::clamp((turned(hue) - 95) / 40, 0.0, 1.0), share = 0.35 + 0.65 * green * green * (3 - 2 * green);
        turn *= share;
        mood *= share;
    }
    hue += turn;
    if (mood > 0) hue = hue_toward(hue, 70, mood);
    else if (mood < 0) hue = hue_toward(hue, 250, -mood);
    chroma *= f->chroma;
    if (f->tint > 0) tinted(chroma, hue, f->tint, f->tint_hue);
    hue = turned(hue);
    if (hue < 0) hue += 360;
    // (a colour that lies beyond the range of the biomes stays where it is, and is not moved further out)
    L = std::clamp(L + f->light, std::min(L, 0.16), std::max(L, 0.95));
    contrast *= f->contrast;
}

}  // namespace

Ramp ramp_of(const Tint& t, Stuff stuff, double L, double C, double hue_deg, double contrast, double drift) {
    const Look& look = look_of(t);
    const Shift& s = look[stuff];
    const Style& st = style_of(t);
    double light = L, chroma = C, hue = hue_deg;
    if (!s.none()) {
        hue = s.to + s.spread * turned(hue_deg - s.from);
        chroma = std::max(0.0, s.kC * C + s.dC);
        if (s.tint > 0) tinted(chroma, hue, s.tint, s.tint_hue);
        hue = turned(hue);
        if (hue < 0) hue += 360;
        light = std::clamp(s.kL * L + s.dL, 0.16, 0.95);
        contrast *= s.contrast;
    }
    if (!st.classic()) restyle(st, stuff, light, chroma, hue, contrast);
    return make_ramp(light, chroma, hue, contrast, drift);
}

}  // namespace spritegen::tiles
