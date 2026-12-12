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
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <utility>
#include <vector>

#include "materials_internal.hpp"
#include "spritegen/detmath.hpp"
#include "spritegen/tiles/core.hpp"
#include "spritegen/tiles/style.hpp"

namespace spritegen::tiles {

namespace {

constexpr std::size_t kStuffs = static_cast<std::size_t>(Stuff::count);

// What becomes of the colour of a stuff.
struct Shift {
    // Hue: `to + spread * (hue - from)`, the difference taken the short way
    // round. `from` is where the stuff lies in the world painted over. A
    // spread below 1 draws its hues together, above 1 it sets them further
    // apart, and a negative one turns them over.
    double from = 0, to = 0, spread = 1;
    double kL = 1, dL = 0;  // lightness: kL * L + dL
    double kC = 1, dC = 0;  // chroma: kC * C + dC
    // Then a tint is mixed in: so much chroma of that hue. (What is nearly
    // grey takes the hue of the tint; what has a colour of its own leans
    // toward it.)
    double tint = 0, tint_hue = 0;
    double contrast = 1;  // of the ramp: scales its steps of lightness
    // nothing becomes of it: the stuff keeps the colours of its world, bit for bit
    bool none() const { return from == to && spread == 1 && kL == 1 && dL == 0 && kC == 1 && dC == 0 && tint == 0 && contrast == 1; }
};

// A biome: what becomes of every stuff of its world (of a world itself,
// nothing), and the kinds of things that it has more or less of.
struct Look {
    Biome biome;
    std::array<Shift, kStuffs> stuff;
    std::vector<Plenty> plenty;
    Shift& operator[](Stuff s) { return stuff[static_cast<std::size_t>(s)]; }
    const Shift& operator[](Stuff s) const { return stuff[static_cast<std::size_t>(s)]; }
};

// One of the two worlds: its colours are its own, and so are its habits.
Look world(int index, const char* name, const char* note, uint32_t sky_high, uint32_t sky_low, std::vector<Plenty> plenty = {}) {
    return Look{Biome{name, note, index, sky_high, sky_low}, {}, std::move(plenty)};
}

// A biome painted over one of them: its shifts are filled in by the caller.
Look over(int index, const char* name, const char* note, uint32_t sky_high, uint32_t sky_low) { return world(index, name, note, sky_high, sky_low); }

// The grass turning: still yellow-green in the sun, gold, amber in the
// hollows. The moss is as green as ever, and the leaves are down.
Look autumn() {
    Look k = over(0, "autumn", "the grass turning gold and amber, leaves down, the moss as green as ever", lch(0.78, 0.055, 240), lch(0.92, 0.045, 85));
    k[Stuff::grass] = {.from = 136, .to = 97, .spread = -3.0, .kL = 1.6, .dL = -0.391, .kC = 0.78};
    k[Stuff::litter] = {.from = 60, .to = 38, .kC = 1.1};
    k[Stuff::moss] = {.kC = 0.92, .tint = 0.010, .tint_hue = 100};
    k[Stuff::leaf] = {.from = 148, .to = 60, .spread = -1.8, .dL = 0.06, .kC = 1.1};  // gold in the sun, orange, rust in the shade
    k[Stuff::water] = {.from = 240, .to = 244, .dL = -0.05, .kC = 0.78};
    k[Stuff::earth] = {.from = 55, .to = 50, .dL = -0.015, .kC = 1.12};
    k[Stuff::sand] = {.dL = -0.01, .kC = 0.9};
    k[Stuff::metal] = {.tint = 0.008, .tint_hue = 70};  // in the low gold light of the season
    k[Stuff::rust] = {.kC = 1.08};
    k.plenty = {{"leaves", 4.0, 450}, {"mushrooms", 2.5}, {"toadstools", 2.0}, {"flowers", 0.35}, {"tall grass", 0.8}, {"tree", 0.85}, {"bare tree", 2.0, 80}};
    return k;
}

// Hoarfrost on the grass, snow where the sand was, black water.
Look frost() {
    Look k = over(1, "frost", "hoarfrost on the grass, snow for sand, dark water", lch(0.80, 0.030, 250), lch(0.93, 0.015, 240));
    k[Stuff::grass] = {.from = 153, .to = 185, .spread = -1.2, .kL = 2.6, .dL = -0.806, .kC = 0.25, .contrast = 0.7};
    k[Stuff::moss] = {.dL = 0.04, .kC = 0.6};
    k[Stuff::leaf] = {.from = 162, .to = 195, .kL = 1.5, .dL = -0.06, .kC = 0.30};  // rimed
    k[Stuff::water] = {.from = 218, .to = 238, .kL = 2.0, .dL = -0.66, .kC = 0.65};
    k[Stuff::earth] = {.dL = 0.05, .kC = 0.5};
    k[Stuff::sand] = {.from = 78, .to = 245, .spread = 0, .dL = 0.085, .kC = 0.35, .contrast = 0.8};
    k[Stuff::stone] = {.dL = 0.02, .kC = 0.7, .tint = 0.012, .tint_hue = 250};
    k[Stuff::wood] = {.kC = 0.7, .tint = 0.008, .tint_hue = 260};
    k[Stuff::straw] = {.dL = 0.04, .kC = 0.6};
    k[Stuff::brick] = {.dL = -0.01, .kC = 0.8};
    k[Stuff::bloom] = {.kC = 0.75};
    k[Stuff::litter] = {.dL = -0.03, .kC = 0.6};
    k[Stuff::gloom] = {.tint = 0.010, .tint_hue = 250};
    k[Stuff::ice] = {.from = 208, .to = 232, .dL = 0.015, .kC = 0.9};  // blue, where its world has it green
    k[Stuff::metal] = {.dL = 0.03, .kC = 0.8, .tint = 0.010, .tint_hue = 240};  // rimed
    k[Stuff::rust] = {.dL = -0.02, .kC = 0.75};
    k.plenty = {{"flowers", 0.15}, {"mushrooms", 0.0}, {"toadstools", 0.0}, {"lily pads", 0.0}, {"leaves", 0.5}, {"reeds", 0.6}, {"tall grass", 0.6},
                {"tuft", 0.7}, {"puddle", 0.0}, {"vine", 0.5}, {"creeper", 0.5}, {"hanging moss", 0.7},
                {"tree", 0.25}, {"bare tree", 5.0, 100}, {"pine", 2.5, 60}, {"bush", 0.3}};
    return k;
}

// Grass like straw, red earth, water holes of turquoise.
Look savanna() {
    Look k = over(0, "savanna", "grass like straw, red earth, turquoise water", lch(0.74, 0.085, 235), lch(0.93, 0.050, 95));
    k[Stuff::grass] = {.from = 136, .to = 97, .spread = 1.5, .kL = 2.24, .dL = -0.74, .kC = 0.66};
    k[Stuff::moss] = {.from = 124, .to = 112, .dL = 0.03, .kC = 0.8};
    k[Stuff::leaf] = {.from = 148, .to = 118, .spread = 0.8, .dL = 0.02, .kC = 0.75};  // olive
    k[Stuff::water] = {.from = 240, .to = 195, .dL = 0.04, .kC = 0.9};
    k[Stuff::earth] = {.from = 55, .to = 43, .dL = 0.04, .kC = 1.35};
    k[Stuff::sand] = {.from = 88, .to = 74, .dL = -0.02, .kC = 1.25};
    k[Stuff::stone] = {.dL = 0.03, .kC = 0.8, .tint = 0.022, .tint_hue = 70};
    k[Stuff::wood] = {.dL = 0.04, .kC = 0.75};
    k[Stuff::brick] = {.from = 33, .to = 45, .dL = 0.08, .kC = 0.8};
    k[Stuff::gloom] = {.tint = 0.020, .tint_hue = 40};
    k[Stuff::metal] = {.dL = 0.02, .kC = 0.9, .tint = 0.012, .tint_hue = 70};  // dusty
    k[Stuff::rust] = {.dL = 0.03, .kC = 1.15};
    k.plenty = {{"tall grass", 0.5}, {"dry grass", 2.2}, {"flowers", 0.4}, {"mushrooms", 0.0}, {"toadstools", 0.0}, {"leaves", 0.3},
                {"boulder", 1.6}, {"stone", 1.6}, {"lily pads", 0.5}, {"puddle", 0.0}, {"tuft", 0.7}, {"vine", 0.5}, {"hanging moss", 0.4},
                {"tree", 0.45}, {"bush", 1.3}, {"bare tree", 2.5}, {"pine", 0.0}};
    return k;
}

// Sour greens, peat, water the colour of tea.
Look swamp() {
    Look k = over(1, "swamp", "sour greens, peat, water the colour of tea", lch(0.62, 0.030, 170), lch(0.80, 0.045, 120));
    k[Stuff::grass] = {.from = 153, .to = 123, .spread = 1.4, .kL = 2.07, .dL = -0.72, .kC = 0.95};
    k[Stuff::moss] = {.from = 146, .to = 118, .dL = 0.06, .kC = 1.4};
    k[Stuff::leaf] = {.from = 162, .to = 132, .spread = 1.2, .dL = -0.03, .kC = 1.05};
    k[Stuff::water] = {.from = 218, .to = 160, .spread = 0.8, .dL = -0.09, .kC = 0.6};
    k[Stuff::white] = {.dL = -0.05, .tint = 0.030, .tint_hue = 125};
    k[Stuff::earth] = {.dL = -0.10, .kC = 0.8};
    k[Stuff::sand] = {.from = 78, .to = 82, .dL = -0.19, .kC = 0.75};
    k[Stuff::stone] = {.dL = -0.05, .kC = 0.5, .tint = 0.030, .tint_hue = 140};
    k[Stuff::wood] = {.dL = -0.07, .kC = 0.85};
    k[Stuff::straw] = {.from = 78, .to = 88, .dL = -0.06, .kC = 0.9};
    k[Stuff::brick] = {.dL = -0.04, .kC = 0.8};
    k[Stuff::litter] = {.dL = -0.04, .kC = 0.8};
    k[Stuff::gloom] = {.tint = 0.015, .tint_hue = 150};
    k[Stuff::snow] = {.dL = -0.035, .tint = 0.012, .tint_hue = 125};
    k[Stuff::ice] = {.from = 208, .to = 165, .dL = -0.07, .kC = 0.7};
    k[Stuff::metal] = {.dL = -0.05, .tint = 0.012, .tint_hue = 140};
    k[Stuff::rust] = {.dL = -0.04, .kC = 0.85};
    k.plenty = {{"reeds", 1.3}, {"lily pads", 2.5}, {"mushrooms", 3.0, 100}, {"toadstools", 2.5}, {"puddle", 5.0}, {"tall grass", 1.15}, {"flowers", 0.5},
                {"vine", 1.6}, {"hanging moss", 1.6}, {"creeper", 1.3}, {"tree", 1.2}, {"bare tree", 4.0, 100}, {"pine", 0.5}, {"bush", 1.2}};
    return k;
}

// Ash over everything; what still has a colour is hot.
Look ashlands() {
    Look k = over(0, "ashlands", "ash on dead grass, black sand, basalt; what has colour is hot", lch(0.36, 0.030, 30), lch(0.70, 0.100, 60));
    k[Stuff::grass] = {.from = 136, .to = 90, .spread = 2.0, .kL = 1.5, .dL = -0.43, .kC = 0.15, .contrast = 0.85};
    k[Stuff::moss] = {.from = 124, .to = 110, .dL = -0.04, .kC = 0.45};
    k[Stuff::leaf] = {.from = 148, .to = 95, .spread = 0.5, .kL = 0.9, .dL = -0.02, .kC = 0.22};  // ashen
    k[Stuff::water] = {.from = 240, .to = 215, .dL = -0.20, .kC = 0.32};
    k[Stuff::white] = {.dL = -0.06, .kC = 0.6};
    k[Stuff::earth] = {.kL = 0.75, .dL = -0.08, .kC = 0.35};
    k[Stuff::sand] = {.dL = -0.40, .kC = 0.2, .contrast = 1.1};
    k[Stuff::stone] = {.kL = 0.62, .kC = 0.6, .tint = 0.008, .tint_hue = 280};
    k[Stuff::wood] = {.kL = 0.8, .dL = -0.16, .kC = 0.4};
    k[Stuff::straw] = {.dL = -0.22, .kC = 0.45};
    k[Stuff::brick] = {.dL = -0.10, .kC = 0.7};
    k[Stuff::bloom] = {.from = 350, .to = 30, .spread = 0.3, .kC = 1.15};
    k[Stuff::gloom] = {.dL = -0.03, .kC = 0.5};
    k[Stuff::snow] = {.dL = -0.09, .kC = 0.5, .tint = 0.006, .tint_hue = 60};  // ash has fallen on it
    k[Stuff::ice] = {.dL = -0.12, .kC = 0.45};
    k[Stuff::metal] = {.kL = 0.8, .dL = -0.04, .kC = 0.6};  // sooty
    k[Stuff::rust] = {.dL = -0.08, .kC = 0.9};
    k.plenty = {{"tall grass", 0.35}, {"flowers", 0.5}, {"mushrooms", 0.5}, {"toadstools", 0.5}, {"leaves", 0.0}, {"lily pads", 0.0}, {"reeds", 0.3},
                {"boulder", 2.0}, {"stone", 2.0}, {"dry grass", 1.5}, {"tuft", 0.4}, {"vine", 0.3}, {"creeper", 0.3}, {"hanging moss", 0.3},
                {"roots", 1.3}, {"tree", 0.0}, {"bush", 0.15}, {"bare tree", 7.0, 140}, {"pine", 0.0}};
    return k;
}

// Blue dusk that does not end; the small things give light.
Look twilight() {
    Look k = over(1, "twilight", "a blue dusk that does not end; the small things give light", lch(0.28, 0.070, 285), lch(0.62, 0.110, 340));
    k[Stuff::grass] = {.from = 153, .to = 210, .spread = 2.6, .kL = 2.07, .dL = -0.813, .kC = 0.68};
    k[Stuff::moss] = {.from = 146, .to = 172, .dL = 0.10, .kC = 1.35};
    k[Stuff::leaf] = {.from = 162, .to = 208, .spread = 2.0, .kL = 0.95, .dL = -0.01, .kC = 1.0};  // teal in the light, indigo in the shade
    k[Stuff::water] = {.from = 218, .to = 285, .spread = 1.5, .kL = 1.3, .dL = -0.308, .kC = 1.05};
    k[Stuff::white] = {.dL = -0.01, .tint = 0.040, .tint_hue = 200};
    k[Stuff::earth] = {.from = 42, .to = 340, .dL = -0.10, .kC = 0.85};
    k[Stuff::sand] = {.from = 78, .to = 300, .spread = 0, .dL = -0.14, .kC = 0.6};
    k[Stuff::stone] = {.dL = -0.10, .kC = 0.7, .tint = 0.030, .tint_hue = 280};
    k[Stuff::wood] = {.from = 46, .to = 10, .dL = -0.10, .kC = 0.7};
    k[Stuff::straw] = {.dL = -0.12, .kC = 0.45, .tint = 0.020, .tint_hue = 290};
    k[Stuff::brick] = {.from = 25, .to = 350, .dL = -0.08, .kC = 0.8};
    k[Stuff::bloom] = {.from = 350, .to = 330, .dL = 0.04, .kC = 1.1};
    k[Stuff::litter] = {.dL = -0.08, .kC = 0.6, .tint = 0.020, .tint_hue = 300};
    k[Stuff::gloom] = {.dL = -0.02, .tint = 0.020, .tint_hue = 280};
    k[Stuff::snow] = {.dL = -0.035, .tint = 0.022, .tint_hue = 285};
    k[Stuff::ice] = {.from = 208, .to = 262, .dL = -0.07, .kC = 1.15};
    k[Stuff::metal] = {.dL = -0.06, .tint = 0.022, .tint_hue = 285};
    k[Stuff::rust] = {.dL = -0.06, .tint = 0.015, .tint_hue = 320};
    k.plenty = {{"mushrooms", 4.0, 70}, {"toadstools", 3.0}, {"flowers", 1.5}, {"lily pads", 1.5}, {"vine", 1.4}, {"tree", 1.0}, {"pine", 2.0, 40}, {"bush", 1.0}};
    return k;
}

// Coral sand, clear water over it, everything in flower.
Look lagoon() {
    Look k = over(0, "lagoon", "coral sand, clear water over it, everything in flower", lch(0.72, 0.100, 235), lch(0.92, 0.040, 200));
    k[Stuff::grass] = {.from = 136, .to = 134, .dL = 0.03, .kC = 1.06};
    k[Stuff::leaf] = {.from = 148, .to = 144, .dL = 0.02, .kC = 1.12};
    k[Stuff::water] = {.from = 240, .to = 205, .spread = 1.2, .dL = 0.07};
    k[Stuff::earth] = {.from = 55, .to = 48, .dL = 0.03, .kC = 1.15};
    k[Stuff::sand] = {.from = 88, .to = 90, .dL = 0.06, .kC = 0.6};
    k[Stuff::stone] = {.dL = 0.04, .tint = 0.008, .tint_hue = 90};
    k[Stuff::wood] = {.dL = 0.03};
    k[Stuff::bloom] = {.kC = 1.15};
    k[Stuff::metal] = {.dL = 0.03, .tint = 0.008, .tint_hue = 200};
    k[Stuff::rust] = {.dL = 0.02};
    k.plenty = {{"flowers", 2.0}, {"lily pads", 1.5}, {"leaves", 0.3}, {"mushrooms", 0.5}, {"vine", 1.5}, {"creeper", 1.3}, {"tree", 1.2}, {"bush", 1.3},
                {"pine", 0.0}};
    return k;
}

const std::vector<Look>& looks() {
    static const std::vector<Look> all = {
        world(0, "temperate", "green lawns, brown earth, blue water", 0xFFE4B884u, 0xFFF0DEBCu),
        world(1, "pine coast", "blue-green grass, dark earth, teal water, warm stone", 0xFFA06E68u, 0xFFA0BEECu,
              {{"pine", 4.0, 110}, {"tree", 0.3}, {"bush", 0.7}}),
        autumn(), frost(), savanna(), swamp(), ashlands(), twilight(), lagoon(),
    };
    return all;
}

const Look& look_of(const Tint& t) {
    const std::vector<Look>& all = looks();
    return all[static_cast<std::size_t>(std::clamp(t.biome, 0, static_cast<int>(all.size()) - 1))];
}

// degrees, the short way round: in (-180, 180]
double turned(double d) {
    while (d > 180) d -= 360;
    while (d <= -180) d += 360;
    return d;
}

}  // namespace

const std::vector<Biome>& biomes() {
    static const std::vector<Biome> all = [] {
        std::vector<Biome> out;
        for (const Look& k : looks()) out.push_back(k.biome);
        return out;
    }();
    return all;
}

int find_biome(std::string_view name) {
    const std::vector<Biome>& all = biomes();
    for (std::size_t i = 0; i < all.size(); ++i)
        if (name == all[i].name) return static_cast<int>(i);
    return -1;
}

const Biome& biome_of(const Tint& t) {
    const std::vector<Biome>& all = biomes();
    return all[static_cast<std::size_t>(std::clamp(t.biome, 0, static_cast<int>(all.size()) - 1))];
}

int world_of(const Tint& t) { return look_of(t).biome.world; }

// What a biome does not say for itself is as in its world.
Plenty plenty_of(const Tint& t, std::string_view kind) {
    const Look& look = look_of(t);
    for (const Plenty& p : look.plenty)
        if (kind == p.kind) return p;
    for (const Plenty& p : looks()[static_cast<std::size_t>(look.biome.world)].plenty)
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
