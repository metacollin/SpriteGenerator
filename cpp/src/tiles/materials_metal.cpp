// Tile generator: surfaces of the machine age in full colour. Concrete,
// tread plate, gratings, corrugated sheet metal, riveted iron and copper.
//
// Every lattice here is that of the tiles moved by half a tile (see
// corner_cell): its seams lie in the middle of tiles, where a straight
// border runs, so that a floor with straight edges is made of whole slabs
// and plates.
#include <algorithm>
#include <cstddef>
#include <string>
#include <utility>

#include "materials_internal.hpp"
#include "spritegen/tiles/draw.hpp"
#include "spritegen/tiles/materials.hpp"

namespace spritegen::tiles {

namespace {

Ink ink_of(int ramp, int tone, int kind) { return Ink{static_cast<uint8_t>(ramp), Canvas::moved(tone, 0), static_cast<uint8_t>(kind)}; }

// The rows of a face nine pixels high, in every tile (see terrain.hpp): the
// face covers rows 11 to 19 of the tile whose middle the border runs along.
// (On smaller tiles the face is lower: it begins as many rows above the
// middle as raised ground of that size covers.)
const int kFaceTop = 11;
int face_top(const Scale& S) { return S.T / 2 - S.pick(2, 3, 5); }

}  // namespace

// ============================================================== concrete ==
//
// Slabs a tile wide, the joints sawn where the edges of a straight ground
// run. A slab is of one batch (one in four a shade darker), with the marks of
// the trowel in a few soft masses, and a stone of the mix showing here and
// there. In a few places oil has soaked into it. Old concrete cracks along
// some borders of a growth race, and weeds grow where the joints cross.
// From the front it is a cast wall: the joints of the formwork, and the
// holes of its ties.

namespace concrete {
enum Ramps { kSlab, kBatch, kStain, kJoint, kWeed };
enum Kinds : uint8_t { kGap = 0, kFace = 1, kGreen = 2 };
}  // namespace concrete

Inks concrete_inks(const Tint& t) {
    const double j = hue_jitter(t, "concrete_hue", 5.0);
    Inks k;
    if (world_of(t) == 0) {
        k.add(ramp_of(t, Stuff::stone, 0.720, 0.010, 85 + j, 0.65));
        k.add(ramp_of(t, Stuff::stone, 0.680, 0.012, 75 + j, 0.65));
        k.add(ramp_of(t, Stuff::stone, 0.520, 0.016, 60 + j, 0.7));   // oil, damp
        k.add(ramp_of(t, Stuff::stone, 0.420, 0.010, 250, 0.8));      // the joints
    } else {
        k.add(ramp_of(t, Stuff::stone, 0.700, 0.012, 230 + j, 0.65));
        k.add(ramp_of(t, Stuff::stone, 0.660, 0.014, 220 + j, 0.65));
        k.add(ramp_of(t, Stuff::stone, 0.500, 0.016, 240 + j, 0.7));
        k.add(ramp_of(t, Stuff::stone, 0.400, 0.012, 260, 0.8));
    }
    k.add(moss_ramp(t));  // weeds
    return k;
}

Canvas draw_concrete(Layout& L, const Where& where) {
    using namespace concrete;
    const int w = L.w(), h = L.h();
    const bool wrap = L.wrap();
    const Read at{wrap};
    const int weather = std::clamp(where.weather, 0, 2);
    const LifeRule anneal = life_rule("B4678/S35678");
    const Grid fleck = L.noise(3);
    Canvas c(w, h, ink_of(kSlab, kMidTone, kFace), wrap);
    const Scale S = L.scale();
    const int T = S.T, half = T / 2, quarter = T / 4;
    if (where.front) {
        // a cast wall: panels of the formwork 32 x 16 (a tile by half of one), joints a line of shade, a tie in each half of a panel
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const CornerCell p = corner_cell(L, x, y);
                const int fy = ((y + L.oy()) % half + half) % half;
                int tone = kMidTone;
                if (p.lx == 0 || fy == 0) {
                    c.set(x, y, ink_of(kJoint, 4, kGap));
                    continue;
                }
                if (fy == 1) tone += 1;
                const bool tie = fy == quarter && (p.lx == quarter || p.lx == 3 * quarter);
                const bool below = fy == quarter + 1 && (p.lx == quarter + 1 || p.lx == 3 * quarter + 1);
                if (tie) tone = 2;
                else if (below) tone += 1;
                else if (at(fleck, x, y) < 6) tone -= 1;
                c.set(x, y, ink_of(kSlab, tone, kFace));
            }
        return c;
    }
    // the marks of the trowel: where two fields of masses agree
    Grid trowel = L.blobs(1, anneal, 0.5, 30);
    {
        const Grid other = L.blobs(5, anneal, 0.5, 30);
        for (std::size_t i = 0; i < trowel.v.size(); ++i) trowel.v[i] = trowel.v[i] && other.v[i];
    }
    const Grid oil = L.blobs(2, anneal, 0.38, 30);
    // cracks: along some borders between the plates of a growth race
    Stones st;
    if (weather > 0) {
        SeedParams sp;
        sp.min_dist = S.d(12.0);
        sp.max_dist = S.d(18.0);
        sp.clear = S.d(5.0);
        RaceParams rp;
        rp.jitter = 1200;
        rp.joints = false;
        st = L.stones(4, sp, rp);
    }
    const auto piece = [&](int x, int y) -> uint16_t { return wrap ? st.labels.get(x, y) : st.labels.open(x, y); };
    const auto cracked = [&](int x, int y) {
        if (weather == 0) return false;
        const uint16_t a = piece(x, y);
        if (!Labels::region(a)) return false;
        for (const auto& d : {std::pair<int, int>{1, 0}, std::pair<int, int>{0, 1}}) {
            const uint16_t b = piece(x + d.first, y + d.second);
            if (b != a && Labels::region(b) && mix64(st.id[a] ^ st.id[b]) % 100 < (weather == 1 ? 4 : 12)) return true;
        }
        return false;
    };
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const CornerCell p = corner_cell(L, x, y);
            if (p.lx == 0 || p.ly == 0) {
                c.set(x, y, ink_of(kJoint, p.ly == 0 ? 4 : 5, kGap));
                continue;
            }
            const uint64_t id = corner_cell_id(L, 9, x, y);
            int tone = kMidTone + ((id >> 8) % 8 == 0 ? -1 : ((id >> 8) % 8 == 7 ? 1 : 0));
            if (p.lx == 1 || p.ly == 1) tone += 1;  // the sawn edge, in the light
            else if (p.lx == T - 1 || p.ly == T - 1) tone -= 1;
            else if (at(trowel, x, y)) tone -= 1;
            const int f = at(fleck, x, y);
            if (f < 5) tone -= 1;
            else if (f > 250) tone += 1;
            Ink k = ink_of((id % 4) == 0 ? kBatch : kSlab, tone, kFace);
            // oil, on a few slabs
            if (at(oil, x, y) && ((id >> 16) % 5) == 0) {
                const bool rim = !at(oil, x - 1, y) || !at(oil, x, y - 1) || !at(oil, x + 1, y) || !at(oil, x, y + 1);
                k = ink_of(kStain, rim ? 6 : 5, kFace);
            }
            if (cracked(x, y)) k = ink_of(kJoint, 4, kGap);
            else if (cracked(x - 1, y) || cracked(x, y - 1)) k = toned(k, 1);  // the lip of the crack, in the light
            c.set(x, y, k);
        }
    // weeds where the joints cross, on old concrete
    if (weather == 2) {
        const Cover covered{where.cover, wrap};
        static const int kTuft[][3] = {{0, 0, 4}, {-1, 0, 5}, {1, 0, 5}, {0, -1, 6}, {-1, -2, 7}, {1, -1, 6}, {2, -2, 7}, {0, 1, 4}};
        const int blades = S.small() ? 5 : 8;  // (a smaller tuft on small tiles)
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const CornerCell p = corner_cell(L, x, y);
                if (p.lx != 0 || p.ly != 0 || !covered(x, y) || (corner_cell_id(L, 11, x, y) % 3) != 0) continue;
                for (int k = 0; k < blades; ++k) c.set(x + kTuft[k][0], y + kTuft[k][1], ink_of(kWeed, kTuft[k][2], kCrisp));
            }
    }
    return c;
}

// =========================================================== tread plate ==
//
// Steel plate with raised bars three pixels long, six apart, every other one
// turned: a herringbone. Each bar is lit at its upper end and throws a
// shadow below it. The plates are a tile wide, bolted at their corners; one
// in five is of a lighter steel. Old plate rusts round its bolts and along
// some of its seams.

namespace plate {
enum Ramps { kSteel, kBright, kRust, kSeam };
enum Kinds : uint8_t { kGap = 0, kPlate = 1, kBar = 2 };
}  // namespace plate

Inks tread_inks(const Tint& t) {
    const double j = hue_jitter(t, "metal_hue", 5.0);
    const double hue = (world_of(t) == 0 ? 245 : 215) + j;
    Inks k;
    k.add(ramp_of(t, Stuff::metal, 0.600, 0.014, hue, 0.9));
    k.add(ramp_of(t, Stuff::metal, 0.680, 0.010, hue - 5, 0.9));
    k.add(ramp_of(t, Stuff::rust, 0.500, 0.080, 48));
    k.add(ramp_of(t, Stuff::metal, 0.380, 0.012, hue + 10, 0.8));
    return k;
}

Canvas draw_tread(Layout& L, const Where& where) {
    using namespace plate;
    const int w = L.w(), h = L.h();
    const Read at{L.wrap()};
    const int weather = std::clamp(where.weather, 0, 2);
    Grid rusty;
    if (weather > 0) rusty = L.blobs(2, life_rule("B4678/S35678"), 0.5, 30);
    const Grid fleck = L.noise(4);
    // (Smaller tiles: plates a tile wide, bars of two pixels on a lattice of four or five.)
    const Scale S = L.scale();
    const int T = S.T, cell = S.pick(4, 5, 6), bar = S.pick(2, 2, 3), b1 = S.px(3), b2 = T - S.px(5);
    Canvas c(w, h, ink_of(kSteel, 4, kPlate), L.wrap());
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const CornerCell p = corner_cell(L, x, y);
            if (p.lx == 0 || p.ly == 0) {
                c.set(x, y, ink_of(kSeam, 3, kGap));
                continue;
            }
            const uint64_t id = corner_cell_id(L, 6, x, y);
            int ramp = (id % 5) == 0 ? kBright : kSteel, tone = 4, kind = kPlate;
            if (p.lx == 1 || p.ly == 1) tone = 6;
            else if (p.lx == T - 1 || p.ly == T - 1) tone = 3;
            // the bars: on a lattice of six from the third pixel, every other one turned
            const int u = ((p.lx - 2) % cell + cell) % cell, v = ((p.ly - 2) % cell + cell) % cell;
            const int i = floor_div(p.lx - 2, cell), j = floor_div(p.ly - 2, cell);
            if (p.lx >= 2 && p.ly >= 2 && p.lx <= T - 3 && p.ly <= T - 3) {
                const int bu = ((i + j) & 1) == 0 ? u : bar + 1 - u;  // (a "/" bar is a "\" bar mirrored)
                if (bu >= 1 && bu <= bar && v == bu) tone = bu == 1 ? 7 : 6, kind = kBar;
                else if (bu >= 1 && bu <= bar && v == bu + 1) tone = 3;
            }
            // bolts at the corners of the plate
            const bool bx = p.lx == b1 || p.lx == b2, by = p.ly == b1 || p.ly == b2, bx2 = p.lx == b1 + 1 || p.lx == b2 + 1, by2 = p.ly == b1 + 1 || p.ly == b2 + 1;
            if ((bx || bx2) && (by || by2)) tone = bx && by ? 7 : (bx2 && by2 ? 2 : 5), kind = kBar;
            // rust, where the damp lies: round the bolts, and along some lengths of seam
            if (weather > 0 && at(rusty, x, y)) {
                const int edge = std::min(std::min(p.lx, T - p.lx), std::min(p.ly, T - p.ly));
                const int bolt = std::min(std::abs(p.lx - b1 - 1), std::abs(p.lx - b2 - 1)) + std::min(std::abs(p.ly - b1 - 1), std::abs(p.ly - b2 - 1));
                const int f = at(fleck, x, y);
                const bool seam = weather == 2 && edge <= 1 + f % 2 && ((id >> (8 + (p.lx + p.ly) / (T / 4))) & 3) == 0;
                const int which = (p.lx < T / 2 ? 0 : 1) + (p.ly < T / 2 ? 0 : 2);  // which bolt is nearest
                const bool rusts = ((id >> (40 + 2 * which)) & 3) < (weather == 1 ? 1u : 3u);
                if (seam || (rusts && bolt <= (weather == 1 ? 2 : 3) - (f > 200 ? 1 : 0))) {
                    ramp = kRust;
                    tone = std::clamp(tone - 1, 2, 5);
                }
            }
            c.set(x, y, ink_of(ramp, tone, kind));
        }
    return c;
}

// =============================================================== grating ==
//
// A grating of bearing bars three pixels apart, tied by cross bars every
// eight, in a frame a tile wide, over a dark pit. The bars throw their shadow
// down and to the right into the holes. Through the holes one sees what runs
// under the floor: cables, laid out by the maze rule (Mazectric), dim.

namespace grating {
enum Ramps { kBars, kPit, kCable, kRust };
enum Kinds : uint8_t { kHole = 0, kBar = 1 };
}  // namespace grating

Inks grating_inks(const Tint& t) {
    const double j = hue_jitter(t, "metal_hue", 5.0);
    Inks k;
    k.add(ramp_of(t, Stuff::metal, 0.640, 0.014, (world_of(t) == 0 ? 240 : 205) + j, 0.9));
    k.add(ramp_of(t, Stuff::gloom, 0.240, 0.020, world_of(t) == 0 ? 265 : 230, 0.7));
    k.add(ramp_of(t, Stuff::dye, 0.360, 0.050, world_of(t) == 0 ? 30 : 180, 0.7));
    k.add(ramp_of(t, Stuff::rust, 0.500, 0.080, 48));
    return k;
}

Canvas draw_grating(Layout& L, const Where& where) {
    using namespace grating;
    const int w = L.w(), h = L.h();
    const Read at{L.wrap()};
    const int weather = std::clamp(where.weather, 0, 2);
    const Grid under = L.blobs(1, life_rule("B3/S1234"), 0.45, 40);
    Grid rusty;
    if (weather > 0) rusty = L.blobs(2, life_rule("B4678/S35678"), 0.5, 30);
    // 2 the frame, 1 a bar, 0 a hole. (Bearing bars three pixels apart at
    // every size; cross bars and the frame in proportion.)
    const Scale S = L.scale();
    const int T = S.T, tie = T / 4, rim = S.small() ? 0 : 1;
    const auto bar = [&](int x, int y) {
        const CornerCell p = corner_cell(L, x, y);
        if (p.lx <= rim || p.ly <= rim || p.lx == T - 1 || p.ly == T - 1) return 2;
        if (p.lx % 3 == 1 || p.ly % tie == tie / 2) return 1;
        return 0;
    };
    Canvas c(w, h, ink_of(kPit, 3, kHole), L.wrap());
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const CornerCell p = corner_cell(L, x, y);
            const int b = bar(x, y);
            if (b == 2) {
                c.set(x, y, ink_of(kBars, p.lx == 0 || p.ly == 0 ? (rim ? 3 : 5) : (p.lx == 1 || p.ly == 1 ? 6 : 4), kBar));
                continue;
            }
            if (b == 1) {
                int ramp = kBars, tone = p.ly % tie == tie / 2 && p.lx % 3 != 1 ? 5 : 6;
                // rust on some lengths of bar (a length: four pixels along, eight down, in its cell)
                if (weather > 0 && at(rusty, x, y) &&
                    mix64(corner_cell_id(L, 8, x, y) + static_cast<uint64_t>(p.lx / 4 + 8 * (p.ly / tie))) % (weather == 1 ? 4 : 2) == 0)
                    ramp = kRust, tone -= 1;
                c.set(x, y, ink_of(ramp, tone, kBar));
                continue;
            }
            const bool shade = bar(x - 1, y) != 0 || bar(x, y - 1) != 0;
            if (!shade && at(under, x / 2 * 2, y / 2 * 2)) c.set(x, y, ink_of(kCable, 4, kHole));
            else c.set(x, y, ink_of(kPit, shade ? 2 : 3, kHole));
        }
    return c;
}

// ============================================================ sheet metal ==
//
// Corrugated sheets on a roof: the ridges run down the roof four pixels apart
// (a lit flank, the crest, the far flank, the valley). A sheet is a tile wide
// and a tile long; it laps over the next, and its lower end lies on the eaves
// of a wall nine pixels high (see the thatch). Screws hold it along two
// purlins. Old sheets rust: in streaks below the screws, along the lower end
// of some sheets, in the valleys; one here and there was replaced by a newer
// one. The roof ends in a capped ridge and in flashing down its sides. From
// the front it is a wall of the same sheets, the ridges upright.

namespace tin {
enum Ramps { kDark, kGalvanized, kRed, kGreen, kNewer, kRust };
enum Kinds : uint8_t { kGap = 0, kSheet = 1 };
const char* const kDesigns[] = {"galvanized", "painted red", "painted green"};
constexpr int kDesignCount = 3;
const int kRidge[4] = {6, 7, 5, 3};  // the tones across a ridge
}  // namespace tin

const int kTinDesigns = tin::kDesignCount;

std::string tin_design(int design) { return tin::kDesigns[((design % tin::kDesignCount) + tin::kDesignCount) % tin::kDesignCount]; }

Inks tin_inks(const Tint& t) {
    const double j = hue_jitter(t, "metal_hue", 5.0);
    Inks k;
    k.add(ramp_of(t, Stuff::metal, 0.300, 0.010, 250, 0.8));
    k.add(ramp_of(t, Stuff::metal, world_of(t) == 0 ? 0.680 : 0.660, 0.012, (world_of(t) == 0 ? 230 : 210) + j, 0.8));
    k.add(ramp_of(t, Stuff::dye, 0.500, 0.120, 28, 0.85));
    k.add(ramp_of(t, Stuff::dye, 0.520, 0.070, 160, 0.85));
    k.add(ramp_of(t, Stuff::metal, 0.720, 0.010, 225 + j, 0.8));
    k.add(ramp_of(t, Stuff::rust, 0.480, 0.085, 46));
    return k;
}

Canvas draw_tin(Layout& L, const Where& where) {
    using namespace tin;
    const int w = L.w(), h = L.h();
    const bool wrap = L.wrap();
    const Read at{wrap};
    const Cover covered{where.cover, wrap};
    const int which = static_cast<int>(where.design % static_cast<uint64_t>(kDesignCount));
    const uint8_t sheet = static_cast<uint8_t>(kGalvanized + which);
    Canvas c(w, h, ink_of(sheet, kMidTone, kSheet), wrap);
    // (Ridges four pixels apart at every size; sheets a tile wide and long.)
    const Scale S = L.scale();
    const int T = S.T, top = face_top(S);
    if (where.front) {
        // a wall of the same sheets: the ridges upright, screws along a girt
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const CornerCell p = corner_cell(L, x, y);
                const int fy = ((y + L.oy()) % T + T) % T;
                int tone = kRidge[p.lx % 4];
                if (p.lx == 0) tone = 2;
                if (fy == top + S.px(4) && p.lx % 8 == 1) tone = 8;
                c.set(x, y, ink_of(sheet, tone, kSheet));
            }
        return c;
    }
    const int weather = std::clamp(where.weather, 0, 2);
    Grid rusty;
    if (weather > 0) rusty = L.blobs(2, life_rule("B4678/S35678"), 0.5, 30);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const int wx = x + L.ox(), wy = y + L.oy();
            const int lx = wx + T / 2 - floor_div(wx + T / 2, T) * T;
            const int ly = wy - top - floor_div(wy - top, T) * T;  // a sheet ends at row 10 of a tile: the eaves
            const uint64_t id = L.box_id(3, x - lx, y - ly, T, T);
            // one sheet in six is a shade lighter, one in six a shade darker
            int tone = kRidge[lx % 4] + ((id >> 12) % 6 == 0 ? -1 : ((id >> 12) % 6 == 5 ? 1 : 0));
            if (lx == 0) tone = 2;                           // the lap between two sheets
            if (ly == T - 1) tone = std::min(8, tone + 1);   // the lower end of a sheet, lit
            else if (ly == 0) tone = std::max(1, tone - 2);  // the shadow of the sheet above
            Ink k = ink_of(weather > 0 && (id % 9) == 0 ? static_cast<int>(kNewer) : static_cast<int>(sheet), tone, kSheet);
            const int p1 = S.px(6), p2 = S.px(22);  // the purlins
            const bool purlin = ly == p1 || ly == p2;
            if (purlin && lx % 8 == 1) k = ink_of(kDark, 7, kSheet);  // a screw on the crest
            if (weather > 0) {
                // rust running down from the screws
                const int run = S.px(2) + static_cast<int>((id >> (8 + 2 * (lx & 15))) % static_cast<uint64_t>(S.px(weather == 1 ? 4 : 9)));
                const bool below = (ly > p1 && ly - p1 <= run) || (ly > p2 && ly - p2 <= run);
                if (below && lx % 8 == 1) k = ink_of(kRust, tone - 1, kSheet);
                // the lower end of some sheets, where the water stands: a ragged band
                const int band = (weather == 1 ? 0 : S.px(2)) + static_cast<int>((id >> (2 * (lx & 15))) % 3);
                if ((id >> 40) % 3 == 0 && ly >= T - 1 - band && ly != T - 1) k = ink_of(kRust, tone - 1, kSheet);
                // the valleys, in patches
                if (weather == 2 && at(rusty, x, y) && lx % 4 == 3) k = ink_of(kRust, 3, kSheet);
            }
            c.set(x, y, k);
        }
    // Where the roof ends: a capped ridge along its top, flashing down its sides.
    if (where.cover) {
        const bool wide = !S.small();  // (small tiles: flashing and a ridge a pixel narrower)
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                if (!covered(x, y)) continue;
                if (!covered(x - 1, y)) c.set(x, y, ink_of(kDark, 5, kGap));
                else if (!covered(x + 1, y)) c.set(x, y, ink_of(kDark, 2, kGap));
                else if (wide && !covered(x - 2, y)) c.set(x, y, ink_of(sheet, 7, kSheet));
                else if (wide && !covered(x + 2, y)) c.set(x, y, ink_of(sheet, 4, kSheet));
                else if (!covered(x, y - 1)) c.set(x, y, ink_of(sheet, 8, kSheet));
                else if (wide && !covered(x, y - 2)) c.set(x, y, ink_of(sheet, 6, kSheet));
                else if (!covered(x, y - (wide ? 3 : 2))) c.set(x, y, ink_of(sheet, 3, kSheet));
            }
    }
    return c;
}

// ========================================================== riveted iron ==
//
// Iron plates, a tile to a cell, laid four ways (whole, in halves either way,
// or a half over two quarters, or in quarters). Where two plates meet one
// laps over the other: its edge catches the light, and it throws a shadow on
// the plate under it. A row of rivets runs along every edge, two pixels in,
// four apart. Old iron rusts in streaks below its rivets, and where the damp
// lies in patches with ragged edges (the regions of Diamoeba).

namespace iron {
enum Ramps { kIron, kWarm, kRust, kDark, kPaint };
enum Kinds : uint8_t { kGap = 0, kPlate = 1, kRivet = 2 };
const char* const kDesigns[] = {"bare iron", "iron painted green"};
constexpr int kDesignCount = 2;

struct Plate {
    int x0, y0, x1, y1;  // in its cell
    uint64_t id;
};

// The plate of a cell (of T x T pixels) that (lx, ly) lies on.
Plate plate_at(uint64_t cell, int lx, int ly, int T = 32) {
    const int m = T / 2;
    int x0 = 0, y0 = 0, x1 = T, y1 = T;
    switch (cell % 5) {
        case 0: break;
        case 1: (ly < m ? y1 : y0) = m; break;
        case 2: (lx < m ? x1 : x0) = m; break;
        case 3:
            (ly < m ? y1 : y0) = m;
            if (ly >= m) (lx < m ? x1 : x0) = m;
            break;
        default:
            (ly < m ? y1 : y0) = m;
            (lx < m ? x1 : x0) = m;
            break;
    }
    return Plate{x0, y0, x1, y1, mix64(cell ^ static_cast<uint64_t>(x0 * 64 + y0))};
}

// Is (lx, ly) a rivet of plate q? (two pixels in from its edges, every four along them)
bool rivet(const Plate& q, int lx, int ly) {
    const int a0 = lx - q.x0, b0 = ly - q.y0, a1 = q.x1 - 1 - lx, b1 = q.y1 - 1 - ly;
    if (a0 < 2 || b0 < 2 || a1 < 2 || b1 < 2) return false;
    if (a0 != 2 && b0 != 2 && a1 != 2 && b1 != 2) return false;
    const int along = a0 == 2 || a1 == 2 ? ly : lx;
    return along % 4 == 2;
}
}  // namespace iron

const int kIronDesigns = iron::kDesignCount;

std::string iron_design(int design) { return iron::kDesigns[((design % iron::kDesignCount) + iron::kDesignCount) % iron::kDesignCount]; }

Inks iron_inks(const Tint& t) {
    const double j = hue_jitter(t, "metal_hue", 5.0);
    Inks k;
    if (world_of(t) == 0) {
        k.add(ramp_of(t, Stuff::metal, 0.440, 0.016, 60 + j, 0.95));
        k.add(ramp_of(t, Stuff::metal, 0.480, 0.020, 45 + j, 0.95));
    } else {
        k.add(ramp_of(t, Stuff::metal, 0.430, 0.020, 240 + j, 0.95));
        k.add(ramp_of(t, Stuff::metal, 0.470, 0.016, 220 + j, 0.95));
    }
    k.add(ramp_of(t, Stuff::rust, 0.460, 0.090, 42));
    k.add(ramp_of(t, Stuff::metal, 0.280, 0.012, 250, 0.8));
    k.add(ramp_of(t, Stuff::dye, 0.420, 0.060, 150, 0.9));  // green paint
    return k;
}

Canvas draw_iron(Layout& L, const Where& where) {
    using namespace iron;
    const int w = L.w(), h = L.h();
    const Read at{L.wrap()};
    const int weather = where.front ? 0 : std::clamp(where.weather, 0, 2);
    const bool painted = where.design % static_cast<uint64_t>(kDesignCount) == 1;
    const Grid fleck = L.noise(3);
    Grid rusty;
    if (weather == 2) {
        rusty = L.blobs(2, life_rule("B35678/S5678"), 0.47, 14);
        const Grid damp = L.blobs(6, life_rule("B4678/S35678"), 0.5, 30);
        for (std::size_t i = 0; i < rusty.v.size(); ++i) rusty.v[i] = rusty.v[i] && damp.v[i];
    }
    const auto plate_of = [&](int x, int y) {
        const CornerCell p = corner_cell(L, x, y);
        return plate_at(corner_cell_id(L, 5, x, y), p.lx, p.ly, L.tile());
    };
    Canvas c(w, h, ink_of(kIron, kMidTone, kPlate), L.wrap());
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const CornerCell p = corner_cell(L, x, y);
            const Plate q = plate_of(x, y);
            const int a0 = p.lx - q.x0, b0 = p.ly - q.y0, a1 = q.x1 - 1 - p.lx, b1 = q.y1 - 1 - p.ly;
            if (a1 == 0 || b1 == 0) {
                c.set(x, y, ink_of(kDark, 3, kGap));  // the plate under this one, in its shadow
                continue;
            }
            int ramp = painted ? kPaint : ((q.id % 4) == 0 ? kWarm : kIron);
            int tone = kMidTone + ((q.id >> 8) % 6 == 0 ? -1 : 0), kind = kPlate;
            if (a0 == 0 || b0 == 0) tone = b0 == 0 && a0 > 0 ? 7 : 6;  // the lapping edge, in the light
            else if (a0 == 1 || b0 == 1) tone += 1;
            const bool is_rivet = rivet(q, p.lx, p.ly);
            bool shadow = false;
            if (!is_rivet) {
                const CornerCell u = corner_cell(L, x - 1, y - 1);
                const Plate r = plate_of(x - 1, y - 1);
                shadow = r.x0 == q.x0 && r.y0 == q.y0 && u.cx == p.cx && u.cy == p.cy && rivet(r, u.lx, u.ly);
            }
            if (is_rivet) tone = 7, kind = kRivet;
            else if (shadow) tone = 3;
            else if (at(fleck, x, y) < 8) tone -= 1;  // pitted
            // paint wears off the edges and rivets, to the iron under it
            if (painted && (is_rivet || ((a0 == 0 || b0 == 0) && at(fleck, x, y) < 90))) ramp = kIron;
            if (weather > 0 && !is_rivet) {
                // rust running down from the rivets above
                bool streak = false;
                for (int k = 1; k <= L.scale().px(weather == 1 ? 3 : 7) && !streak; ++k) {
                    const CornerCell u = corner_cell(L, x, y - k);
                    const Plate r = plate_of(x, y - k);
                    if (rivet(r, u.lx, u.ly) && mix64(r.id + static_cast<uint64_t>(u.lx * 32 + u.ly)) % (weather == 1 ? 5 : 2) == 0 && k <= L.scale().px(2) + static_cast<int>(r.id % static_cast<uint64_t>(L.scale().px(6)))) streak = true;
                }
                if (streak) ramp = kRust, tone = std::min(tone, 4);
                if (weather == 2 && at(rusty, x, y)) ramp = kRust, tone = at(fleck, x, y) < 60 ? 3 : 4;
            }
            c.set(x, y, ink_of(ramp, tone, kind));
        }
    return c;
}

// ================================================================ copper ==
//
// Copper sheet on a roof: standing seams down the roof every eight pixels,
// flat seams across, staggered from pan to pan. New copper is bright, each
// pan a shade off its neighbours, hammered here and there. It turns brown,
// with green running down from some of the flat seams; in the end it is
// green, the brown showing in patches. Brass stays yellow and darkens. The
// roof ends in a ridge and in flashing, as the sheet metal does.

namespace copper {
enum Ramps { kNew, kBrown, kGreen, kGreenDark, kDark };
enum Kinds : uint8_t { kGap = 0, kPan = 1 };
const char* const kDesigns[] = {"copper", "brass"};
constexpr int kDesignCount = 2;
}  // namespace copper

const int kCopperDesigns = copper::kDesignCount;

std::string copper_design(int design) { return copper::kDesigns[((design % copper::kDesignCount) + copper::kDesignCount) % copper::kDesignCount]; }

Inks copper_inks(const Tint& t) {
    const double j = hue_jitter(t, "copper_hue", 4.0) + (world_of(t) == 0 ? 0.0 : -8.0);  // (the pine coast's is rosier)
    Inks k;
    k.add(ramp_of(t, Stuff::rust, 0.640, 0.115, 48 + j, 0.9));      // new copper
    k.add(ramp_of(t, Stuff::rust, 0.460, 0.060, 38 + j, 0.9));      // brown
    k.add(ramp_of(t, Stuff::rust, 0.700, 0.065, 172 + j, 0.85));    // verdigris
    k.add(ramp_of(t, Stuff::rust, 0.580, 0.055, 185 + j, 0.85));
    k.add(ramp_of(t, Stuff::metal, 0.300, 0.020, 250, 0.8));
    k.add(ramp_of(t, Stuff::rust, 0.720, 0.100, 88 + j, 0.85));     // brass
    k.add(ramp_of(t, Stuff::rust, 0.540, 0.065, 78 + j, 0.85));     // brass, darkened
    return k;
}

Canvas draw_copper(Layout& L, const Where& where) {
    using namespace copper;
    const int w = L.w(), h = L.h();
    const bool wrap = L.wrap();
    const Read at{wrap};
    const Cover covered{where.cover, wrap};
    const bool brass = where.design % static_cast<uint64_t>(kDesignCount) == 1;
    const int weather = where.front ? 0 : std::clamp(where.weather, 0, 2);
    const Grid fleck = L.noise(3);
    Grid green;
    if (weather == 2 && !brass) green = L.blobs(2, life_rule("B35678/S5678"), 0.47, 14);
    const uint8_t bright = brass ? 5 : kNew, aged = brass ? 6 : kBrown;
    Canvas c(w, h, ink_of(bright, kMidTone, kPan), wrap);
    // (Pans a quarter of a tile wide and half of one long, at every size.)
    const Scale S = L.scale();
    const int T = S.T, pw = T / 4, ph = T / 2;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const int wx = x + L.ox(), wy = y + L.oy();
            const int col = floor_div(wx + T / 2, pw), lx = wx + T / 2 - col * pw;
            const int shift = (col & 1) ? pw : 0;
            const int row = floor_div(wy + T / 2 + shift, ph), ly = wy + T / 2 + shift - row * ph;
            const uint64_t pan = L.box_id(7, x - lx, y - ly, pw, ph);
            int ramp = weather == 0 ? bright : aged;
            int tone = kMidTone + ((pan % 5) == 0 ? -1 : ((pan % 7) == 0 ? 1 : 0));
            const int f = at(fleck, x, y);
            if (lx == 0) tone = !where.front && ly == 1 ? 8 : 7;   // the standing seam, lit, brightest over a flat seam
            else if (lx == 1) tone = !where.front && ly == 0 ? 1 : 3;  // its shadow, deepest where a flat seam meets it
            else if (!where.front && ly == 0) tone = 4;  // a flat seam
            else if (!where.front && ly == 1) tone = std::min(tone + 1, 7);
            else if (f < 3) tone -= 2;                   // hammered, a deep dent
            else if (f < 10) tone -= 1;
            else if ((pan >> 5) % 3 == 0 && (lx + ly) % 9 == 0) tone += 1;  // a sheen across the pan
            if (weather > 0 && !brass) {
                // verdigris: running down from the flat seams of some pans, along the standing seams, and in patches
                const int run = static_cast<int>((pan >> (8 + 4 * (lx & 7))) % static_cast<uint64_t>(S.px(14)));
                const bool streak = (pan >> 2) % (weather == 1 ? 4 : 2) == 0 && lx >= 2 && ly >= 1 && ly <= (weather == 1 ? run / 2 : run);
                const bool seam = lx <= 1 && (weather == 2 || (pan >> 3) % 3 == 0);
                const bool patch = weather == 2 && at(green, x, y) != 0;
                if (streak || seam || patch) ramp = tone >= 6 ? kGreen : kGreenDark, tone = std::min(tone, 6);
                else if (weather == 1 && ly >= 2 && lx >= 2 && run > S.px(10)) tone += 1;  // a lighter streak of oxide
            }
            c.set(x, y, ink_of(ramp, tone, lx <= 1 ? kGap : kPan));
        }
    if (where.cover && !where.front) {
        const bool wide = !S.small();  // (small tiles: flashing and a ridge a pixel narrower)
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                if (!covered(x, y)) continue;
                const uint8_t edge = weather == 0 ? bright : aged;
                if (!covered(x - 1, y)) c.set(x, y, ink_of(kDark, 5, kGap));
                else if (!covered(x + 1, y)) c.set(x, y, ink_of(kDark, 2, kGap));
                else if (wide && !covered(x - 2, y)) c.set(x, y, ink_of(edge, 7, kPan));
                else if (wide && !covered(x + 2, y)) c.set(x, y, ink_of(edge, 4, kPan));
                else if (!covered(x, y - 1)) c.set(x, y, ink_of(edge, 8, kPan));
                else if (wide && !covered(x, y - 2)) c.set(x, y, ink_of(edge, 6, kPan));
                else if (!covered(x, y - (wide ? 3 : 2))) c.set(x, y, ink_of(edge, 3, kPan));
            }
    }
    return c;
}

}  // namespace spritegen::tiles
