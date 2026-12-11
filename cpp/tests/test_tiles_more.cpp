// Tile generator checks for the later grounds:
//  * more_materials: lava glows in a loop and its crust lies still; the notches of the thatch are triangles; the rug is
//    symmetric, its band follows its edge, and its designs differ
//  * more_terrain: the new stacks fit together from tiles in every frame; only lava moves; it has a bank of crust and
//    scorches the ground; a roof stands on a wall; a rug has a fringe; the seed chooses designs
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>
#include <vector>

#include "check.hpp"
#include "spritegen/palette.hpp"
#include "spritegen/tiles.hpp"

using namespace spritegen;
using namespace spritegen::tiles;

namespace {

long differing_pixels(const Image& a, const Image& b) {
    if (a.width != b.width || a.height != b.height) return -1;
    long diff = 0;
    for (std::size_t i = 0; i < a.rgba.size(); i += 4) diff += std::memcmp(&a.rgba[i], &b.rgba[i], 4) != 0;
    return diff;
}

double lightness(const Image& img, int x, int y) { return rgba_to_oklab(img.get(x, y)).L; }

// A map with the given grounds in blocks of two by two corners, picked by a hash.
TileMap patchwork(int W, int H, const Staging& g, uint64_t seed, const std::vector<int>& grounds) {
    TileMap m(W, H, g, seed);
    const FeatureRng r(seed, salt("more_test"));
    for (int j = 0; j <= H; ++j)
        for (int i = 0; i <= W; ++i) {
            const uint64_t block = static_cast<uint64_t>((i + 1) / 2) * 64 + static_cast<uint64_t>(j / 2);
            m.at(i, j) = static_cast<uint8_t>(grounds[static_cast<std::size_t>(r.fork(block).below(static_cast<int>(grounds.size())))]);
        }
    return m;
}

// Ground `inner` at the corners from (x0, y0) to (x1, y1), `outer` at the rest.
TileMap block(int W, int H, const Staging& g, uint64_t seed, int outer, int inner, int x0, int y0, int x1, int y1) {
    TileMap m(W, H, g, seed);
    for (int j = 0; j <= H; ++j)
        for (int i = 0; i <= W; ++i) m.at(i, j) = static_cast<uint8_t>(i >= x0 && i <= x1 && j >= y0 && j <= y1 ? inner : outer);
    return m;
}

// every colour of one ramp of a material, or of all of them (ramp < 0)
std::set<uint32_t> colours_of(const char* material, const Tint& tint, int ramp = -1) {
    std::set<uint32_t> out;
    const Inks inks = find_material(material)->inks(tint);
    for (std::size_t k = 0; k < inks.ramps.size(); ++k)
        if (ramp < 0 || static_cast<std::size_t>(ramp) == k) out.insert(inks.ramps[k].begin(), inks.ramps[k].end());
    return out;
}

// a rug on a floor of boards
std::vector<Ground> rug_stack(int design, int fringe) {
    std::vector<Ground> s(2);
    s[0].material = find_material("planks");
    s[1].material = find_material("carpet");
    s[1].straight = true;
    s[1].design = design;
    s[1].fringe = fringe;
    return s;
}

}  // namespace

TEST_SUITE(more_materials) {
    // ---- lava: the glow goes around in a loop, a step per frame, and repeats with the tiles
    {
        long wrong = 0;
        std::set<int> seen;
        for (int y = -40; y <= 40; y += 3)
            for (int x = -40; x <= 40; x += 3)
                for (int f = 0; f < kLavaFrames; ++f) {
                    const int p = lava_phase(x, y, f);
                    seen.insert(p);
                    wrong += p < 0 || p >= kLavaFrames;
                    wrong += lava_phase(x, y, f + kLavaFrames) != p || lava_phase(x, y, f - kLavaFrames) != p;
                    wrong += lava_phase(x + 32, y, f) != p || lava_phase(x, y + 32, f) != p;
                    wrong += lava_phase(x, y, f + 1) != (p + 1) % kLavaFrames;
                }
        CHECK(wrong == 0, "the glow is out of step in %ld places", wrong);
        CHECK(static_cast<int>(seen.size()) == kLavaFrames, "the glow has %zu steps", seen.size());
        // waves, not one flash: at any time every step of the loop is somewhere
        std::set<int> at_once;
        for (int y = 0; y < 32; ++y)
            for (int x = 0; x < 32; ++x) at_once.insert(lava_phase(x, y, 0));
        CHECK(static_cast<int>(at_once.size()) == kLavaFrames, "one frame shows %zu steps of the loop", at_once.size());

        const Material* lava = find_material("lava");
        CHECK(lava && lava->frames == kLavaFrames && lava->period_x == 32 && lava->period_y == 32, "lava: frames and periods");
        std::vector<Canvas> frames;
        for (int f = 0; f < kLavaFrames; ++f) {
            TorusLayout L(64, 64, 5);
            Where where;
            where.frame = f;
            frames.push_back(draw_lava(L, where));
        }
        // the crust (every kind but 0, the molten rock) lies still, and only molten rock changes its tone
        long crust = 0, moved = 0, tone_only = 0, molten = 0;
        for (std::size_t i = 0; i < frames[0].px.size(); ++i) {
            const Ink first = frames[0].base_at(i);
            molten += first.kind == 0;
            crust += first.kind != 0;
            for (int f = 1; f < kLavaFrames; ++f) {
                const Ink now = frames[static_cast<std::size_t>(f)].base_at(i);
                moved += first.kind != 0 && !(now == first);
                tone_only += now.kind != first.kind || now.ramp != first.ramp;
            }
        }
        CHECK(moved == 0 && tone_only == 0, "lava: %ld pixels of crust change, %ld change more than their tone", moved, tone_only);
        CHECK(molten * 5 > crust && crust * 5 > molten, "lava: %ld pixels molten, %ld crust", molten, crust);
        for (int f = 0; f < kLavaFrames; ++f) {
            long diff = 0;
            const Canvas& a = frames[static_cast<std::size_t>(f)];
            const Canvas& b = frames[static_cast<std::size_t>((f + 1) % kLavaFrames)];
            for (std::size_t i = 0; i < a.px.size(); ++i) diff += !(a.px[i] == b.px[i]);
            CHECK(diff * 20 > molten, "lava: frames %d and %d differ in %ld pixels only", f, (f + 1) % kLavaFrames, diff);
        }
    }

    // ---- thatch: courses of 16 pixels, counted from 5 rows above the middle of a tile; the notches in the lower edge
    // of a course (kind 0) are triangles of at most six rows, widest at the edge
    {
        TorusLayout L(96, 96, 7);
        const Canvas c = draw_thatch(L);
        long gaps = 0, floating = 0, deep = 0;
        for (int y = 0; y < 96; ++y)
            for (int x = 0; x < 96; ++x) {
                if (c.get(x, y).kind != 0) continue;
                ++gaps;
                const int row = (y + 5) % 16;  // in its course
                deep += row < 10;
                if (row < 15) floating += c.get(x - 1, y + 1).kind != 0 || c.get(x, y + 1).kind != 0 || c.get(x + 1, y + 1).kind != 0;
            }
        CHECK(gaps > 96 * 96 / 100 && gaps < 96 * 96 / 8, "thatch: %ld pixels of notches", gaps);
        CHECK(floating == 0 && deep == 0, "thatch: %ld pixels of notches do not stand on wider rows, %ld are too deep", floating, deep);
        // where the roof ends it has a ridge along the top and boards down the sides; nothing changes further in
        Grid cover(96, 96);
        for (int y = 16; y < 80; ++y)
            for (int x = 16; x < 80; ++x) cover.at(x, y) = 1;
        TorusLayout L2(96, 96, 7);
        Where where;
        where.cover = &cover;
        const Canvas roofed = draw_thatch(L2, where);
        long ridge = 0, boards = 0, inside = 0;
        for (int y = 16; y < 80; ++y)
            for (int x = 16; x < 80; ++x) {
                const bool differs = !(roofed.get(x, y) == c.get(x, y));
                if (x >= 18 && x < 78 && y >= 19) inside += differs;
                if (y == 16 && x >= 18 && x < 78) ridge += differs;
                if ((x == 16 || x == 79) && y >= 20) boards += differs;
            }
        CHECK(inside == 0, "thatch: the roof's edges change %ld pixels far from them", inside);
        CHECK(ridge >= 50 && boards >= 100, "thatch: %ld pixels of ridge, %ld of boards", ridge, boards);
    }

    // ---- the rug
    {
        CHECK(kCarpetDesigns >= 4, "there are %d designs of the rug", kCarpetDesigns);
        const Material* carpet = find_material("carpet");
        CHECK(carpet && carpet->period_x == 32 && carpet->period_y == 32 && carpet->frames == 1, "carpet: periods");
        // a rug whose edges lie in the middle of tiles: from (16, 16) to (111, 79)
        const int W = 128, H = 96, x0 = 16, y0 = 16, x1 = 111, y1 = 79;
        Grid cover(W, H);
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) cover.at(x, y) = 1;
        std::vector<Canvas> fields;
        std::set<std::string> names;
        for (int design = 0; design < kCarpetDesigns; ++design) {
            TorusLayout L(W, H, 3), L2(W, H, 3);
            Where where;
            where.design = static_cast<uint64_t>(design);
            fields.push_back(draw_carpet(L, where));
            where.cover = &cover;
            const Canvas c = draw_carpet(L2, where);
            const std::string name = carpet_design(design);
            names.insert(name);
            CHECK(name.find("border: ") == 0 && name.find("field: ") != std::string::npos, "design %d is called \"%s\"", design, name.c_str());
            CHECK(carpet_design(design + kCarpetDesigns) == name, "design %d: the designs do not go around", design);
            // The yarn of every pixel (its ramp; the tone of the ground varies with the dye): the same in the mirror,
            // left to right and top to bottom.
            long lopsided = 0, figures = 0, ground = 0;
            std::set<int> ramps;
            const uint8_t base = fields.back().get(x0 + 8, y0 + 8).ramp;  // the corner of the field is ground
            for (int y = y0; y <= y1; ++y)
                for (int x = x0; x <= x1; ++x) {
                    const Ink ink = c.get(x, y);
                    ramps.insert(ink.ramp);
                    lopsided += c.get(x0 + x1 - x, y).ramp != ink.ramp || c.get(x, y0 + y1 - y).ramp != ink.ramp;
                    if (x >= x0 + 8 && x <= x1 - 8 && y >= y0 + 8 && y <= y1 - 8) (ink.ramp == base ? ground : figures) += 1;
                }
            CHECK(lopsided == 0, "design %d: %ld pixels of the rug differ from their mirror image", design, lopsided);
            CHECK(ramps.size() >= 3, "design %d is woven from %zu yarns", design, ramps.size());
            CHECK(figures * 6 > ground && ground * 3 > figures, "design %d: %ld pixels of figures on %ld of ground", design, figures, ground);
            // The band: the outermost row is one yarn all round, the next is another, and so is the row before the
            // field; in between there are figures. Beyond the band the rug is its field, whatever it covers.
            std::set<uint32_t> edge, line, inner, between;
            long field_changed = 0, crisp_near = 0;
            const auto yarn = [](const Ink& ink) { return static_cast<uint32_t>(ink.ramp) * 16 + ink.tone; };
            for (int y = y0; y <= y1; ++y)
                for (int x = x0; x <= x1; ++x) {
                    const int depth = std::min(std::min(x - x0, x1 - x), std::min(y - y0, y1 - y));
                    const Ink ink = c.get(x, y);
                    if (depth == 0) edge.insert(yarn(ink));
                    else if (depth == 1) line.insert(yarn(ink));
                    else if (depth == 7) inner.insert(yarn(ink));
                    else if (depth < 7) between.insert(yarn(ink));
                    else field_changed += !(ink == fields.back().get(x, y));
                    // what lies further from the edge than a base ink may look is crisp
                    crisp_near += depth < kBaseReach && ink.kind == kCrisp;
                    crisp_near += depth >= kBaseReach && depth <= 7 && ink.kind != kCrisp;
                }
            CHECK(edge.size() == 1 && line.size() == 1 && inner.size() == 1 && edge != line, "design %d: the lines of the band are not lines", design);
            CHECK(between.size() >= 2, "design %d: the band has no figures", design);
            CHECK(field_changed == 0 && crisp_near == 0, "design %d: %ld pixels of the field change with the edge; %ld pixels of the wrong kind", design,
                  field_changed, crisp_near);
            // the band runs up the sides as it runs along the top: the corner is the same picture turned over
            long corner = 0;
            for (int b = 0; b < 24; ++b)
                for (int a = 0; a < 24; ++a)
                    if (std::min(a, b) < 8) corner += yarn(c.get(x0 + a, y0 + b)) != yarn(c.get(x0 + b, y0 + a));
            CHECK(corner == 0, "design %d: %ld pixels of the corner differ from the corner turned over", design, corner);
            // nothing is drawn where the rug does not show
            long outside = 0;
            for (int y = 0; y < H; ++y)
                for (int x = 0; x < W; ++x)
                    if (!cover.get(x, y)) outside += c.get(x, y).kind == kCrisp || !(c.base(x, y) == fields.back().base(x, y));
            CHECK(outside == 0, "design %d: %ld pixels change outside the rug", design, outside);
        }
        CHECK(static_cast<int>(names.size()) == kCarpetDesigns, "%zu of %d designs have a name of their own", names.size(), kCarpetDesigns);
        for (std::size_t a = 0; a < fields.size(); ++a)
            for (std::size_t b = a + 1; b < fields.size(); ++b) {
                long diff = 0;
                for (std::size_t i = 0; i < fields[a].px.size(); ++i) diff += !(fields[a].px[i] == fields[b].px[i]);
                CHECK(diff * 10 > W * H, "designs %zu and %zu differ in %ld pixels only", a, b, diff);
            }
        // a rug of any shape: the outermost row follows the edge
        {
            TorusLayout blobs(W, H, 11), L(W, H, 3);
            const Grid shape = blobs.blobs(1, life_rule("B5678/S45678"), 0.5, 12);
            Where where;
            where.cover = &shape;
            const Canvas c = draw_carpet(L, where);
            std::set<uint32_t> edge;
            long rim = 0;
            for (int y = 0; y < H; ++y)
                for (int x = 0; x < W; ++x) {
                    if (!shape.get(x, y)) continue;
                    bool at_edge = false;
                    for (int dy = -1; dy <= 1; ++dy)
                        for (int dx = -1; dx <= 1; ++dx) at_edge = at_edge || !shape.get(x + dx, y + dy);
                    if (!at_edge) continue;
                    ++rim;
                    edge.insert(static_cast<uint32_t>(c.get(x, y).ramp) * 16 + c.get(x, y).tone);
                }
            CHECK(rim > 100 && edge.size() == 1, "a rug of any shape: %ld pixels of edge in %zu yarns", rim, edge.size());
        }
    }

    // ---- cracked earth: plates with cracks (kind 0) between them, a pixel or two wide
    {
        TorusLayout L(96, 96, 9);
        const Canvas c = draw_cracked(L);
        long cracks = 0, thick = 0;
        for (int y = 0; y < 96; ++y)
            for (int x = 0; x < 96; ++x) {
                if (c.base(x, y).kind != 0) continue;
                ++cracks;
                bool all = true;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) all = all && c.base(x + dx, y + dy).kind == 0;
                thick += all;
            }
        CHECK(cracks * 100 > 96 * 96 * 10 && cracks * 100 < 96 * 96 * 40, "cracked earth: %ld pixels of cracks", cracks);
        CHECK(thick * 50 < cracks, "cracked earth: %ld pixels lie deep inside a crack", thick);
    }
}

TEST_SUITE(more_terrain) {
    Staging rich, classic;
    classic.codes = 1;
    const Tint tint{0, 3};

    // ---- the two new stacks: every frame of a map is the same picture put together from tiles
    struct Sample {
        const char* name;
        std::vector<Ground> stack;
        TileMap (*scene)(uint64_t, const Staging&);
    };
    const Sample samples[] = {{"village", village_grounds(), village_map}, {"badlands", badlands_grounds(), badlands_map}};
    for (const Sample& sample : samples) {
        std::vector<int> all;
        for (std::size_t k = 0; k < sample.stack.size(); ++k) all.push_back(static_cast<int>(k));
        for (const Staging* g : {&rich, &classic}) {
            Tiler tiler(sample.stack, *g, tint, 3);
            CHECK(tiler.frames() == 8, "%s: %d frames", sample.name, tiler.frames());
            TileMap m = patchwork(6, 5, *g, 21, all);
            fit_codes(m, sample.stack, *g);
            for (const int frame : {0, 5}) {
                const long diff = differing_pixels(tiler.assemble(m, frame), tiler.render(m, frame));
                CHECK(diff == 0, "%s, %d codes, frame %d: %ld pixels differ between tiles and the whole map", sample.name, g->codes, frame, diff);
            }
        }
        // the sample scene uses every ground of its stack
        const TileMap scene = sample.scene(1, rich);
        std::set<int> used(scene.ground.begin(), scene.ground.end());
        CHECK(used.size() == sample.stack.size(), "%s: the scene shows %zu of %zu grounds", sample.name, used.size(), sample.stack.size());
        CHECK(!(sample.scene(2, rich).ground == scene.ground), "%s: the scene does not depend on the seed", sample.name);
    }

    // ---- lava in the badlands: 0 lava, 1 dirt
    {
        const std::vector<Ground> stack = badlands_grounds();
        Tiler tiler(stack, rich, tint, 3);
        TileMap m = block(6, 5, rich, 5, 1, 0, 1, 1, 4, 3);
        fit_codes(m, stack, rich);
        const Grid ground = tiler.grounds(m);
        const int w = ground.w, h = ground.h;
        std::vector<Image> frames;
        for (int f = 0; f < 8; ++f) frames.push_back(tiler.assemble(m, f));
        // how far the nearest pixel of lava is (squared, up to 99), and the nearest that is not
        const auto nearest = [&](int x, int y, bool lava) {
            int best = 99;
            for (int dy = -6; dy <= 6; ++dy)
                for (int dx = -6; dx <= 6; ++dx)
                    if (dx * dx + dy * dy < best && (ground.open(x + dx, y + dy, 1) == 0) == lava) best = dx * dx + dy * dy;
            return best;
        };
        // Only lava moves, and all through the loop; a tile without lava at a corner is one picture.
        long moved_outside = 0, moved_inside = 0, inside = 0, bank = 0, bank_light = 0, bank_crust = 0;
        const std::set<uint32_t> crust = colours_of("lava", tint, 0);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                bool moves = false;
                for (int f = 1; f < 8; ++f) moves = moves || frames[static_cast<std::size_t>(f)].get(x, y) != frames[0].get(x, y);
                if (ground.get(x, y) != 0) {
                    moved_outside += moves && nearest(x, y, true) > 9;  // (the smoothing of the border reaches three pixels)
                    continue;
                }
                // the bank: lava with other ground within a pixel has cooled to crust, and never glows
                if (nearest(x, y, false) <= 2) {
                    ++bank;
                    bank_crust += crust.count(frames[0].get(x, y)) != 0;
                    for (const Image& frame : frames) bank_light += lightness(frame, x, y) > 0.5;
                } else if (nearest(x, y, false) > 16) {
                    ++inside;
                    moved_inside += moves;
                }
            }
        CHECK(moved_outside == 0, "badlands: %ld pixels away from the lava move", moved_outside);
        CHECK(inside > 1500 && moved_inside * 4 > inside, "badlands: %ld of %ld pixels of lava move", moved_inside, inside);
        CHECK(bank > 300 && bank_light == 0 && bank_crust * 2 > bank, "badlands: of %ld pixels of the bank, %ld glow and %ld are plain crust", bank, bank_light,
              bank_crust);
        long still = 0, checked = 0;
        for (int j = 0; j < m.H; ++j)
            for (int i = 0; i < m.W; ++i) {
                const TileId id = tile_id(m, i, j);
                if (id.ground[0] == 0 || id.ground[1] == 0 || id.ground[2] == 0 || id.ground[3] == 0) continue;
                ++checked;
                still += &tiler.tile(id, 0) == &tiler.tile(id, 5);
            }
        CHECK(checked >= 8 && still == checked, "badlands: %ld of %ld tiles without lava are one picture", still, checked);
        // The ground beside the lava is scorched: darker than the same ground far from any lava. (The same map all
        // dirt has the same codes: the dirt is laid out alike.)
        TileMap plain = m;
        for (uint8_t& t : plain.ground) t = 1;
        const Image dry = tiler.assemble(plain);
        long edge = 0, edge_darker = 0, band = 0, band_darker = 0, lighter = 0, far = 0, far_same = 0;
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                if (ground.get(x, y) != 1) continue;
                const int near = nearest(x, y, true);
                const double now = lightness(frames[0], x, y), before = lightness(dry, x, y);
                lighter += near <= 10 && now > before + 1e-9;
                if (near <= 2) ++edge, edge_darker += now < before - 1e-9;
                else if (near <= 5) ++band, band_darker += now < before - 1e-9;
                else if (near > 81) ++far, far_same += frames[0].get(x, y) == dry.get(x, y);
            }
        CHECK(edge > 200 && edge_darker * 100 >= edge * 95, "scorched: %ld of %ld pixels at the bank are darker", edge_darker, edge);
        CHECK(band > 200 && band_darker * 100 >= band * 90, "scorched: %ld of %ld pixels behind it are darker", band_darker, band);
        CHECK(lighter == 0, "scorched: %ld pixels beside the lava are lighter", lighter);
        CHECK(far > 1000 && far_same == far, "scorched: %ld of %ld pixels far from the lava are as they were", far_same, far);
    }

    // ---- a roof on a wall: 2 grass, 7 thatch with a wall of boards (the village)
    {
        const std::vector<Ground> stack = village_grounds();
        std::vector<Ground> low = stack;
        low[7].raised = 0;
        Tiler high(stack, rich, tint, 3), flat(low, rich, tint, 3);
        TileMap m = block(5, 4, rich, 5, 2, 7, 1, 1, 3, 2);
        fit_codes(m, stack, rich);
        const int x0 = 16, x1 = 111, y1 = 79;  // the roof: these columns, down to this row
        const Image with = high.assemble(m), without = flat.assemble(m);
        CHECK(differing_pixels(with, high.render(m)) == 0, "a roof on a wall: tiles and the whole map differ");
        // The wall takes the roof's last five rows and four rows below its border. Its colours are those of the
        // boards, but for blades of grass before its foot. Above it nothing changes; beside the roof and below the
        // wall there is only shadow.
        const int top = y1 - 4, foot = y1 + 4;
        const std::set<uint32_t> boards = colours_of("planks", tint), grass = colours_of("grass", tint);
        long wall = 0, of_boards = 0, of_other = 0, changed_above = 0, lighter = 0, far = 0;
        for (int y = 0; y < with.height; ++y)
            for (int x = 0; x < with.width; ++x) {
                const bool differs = with.get(x, y) != without.get(x, y);
                if (x >= x0 && x <= x1 && y >= top && y <= foot) {
                    ++wall;
                    of_boards += boards.count(with.get(x, y)) != 0;
                    of_other += !boards.count(with.get(x, y)) && !grass.count(with.get(x, y));
                    continue;
                }
                if (y < top && x <= x1) changed_above += differs;
                if (differs) {
                    lighter += lightness(with, x, y) > lightness(without, x, y) + 1e-9;
                    far += x > x1 + 4 || y > foot + 4;
                }
            }
        CHECK(wall == 96 * 9 && of_boards * 100 >= wall * 90 && of_other == 0, "the wall: %ld of %ld pixels are boards, %ld neither boards nor grass", of_boards,
              wall, of_other);
        CHECK(changed_above == 0, "the wall changes %ld pixels of the roof above it", changed_above);
        CHECK(lighter == 0 && far == 0, "the shadow of the roof: %ld pixels are lighter, %ld lie far from it", lighter, far);
        // the wall is in the shadow of the eaves: its first row is darker than its fourth (both rows of one board)
        double first = 0, fourth = 0;
        for (int x = x0 + 12; x < x1 - 12; ++x) first += lightness(with, x, top), fourth += lightness(with, x, top + 3);
        CHECK(first < fourth - 2.0, "the wall under the eaves: lightness %.2f in its first row, %.2f in its fourth", first, fourth);
        // the roof ends on the lower edge of a course, which catches the light (but for the notches in it)
        int lit = 0, columns = 0;
        for (int x = x0 + 12; x < x1 - 12; ++x) ++columns, lit += lightness(with, x, top - 1) > lightness(with, x, top - 7);
        CHECK(lit * 2 > columns, "the eaves: %d of %d pixels of the roof's last row are lighter than those six rows above", lit, columns);
    }

    // ---- a rug has a fringe: threads of undyed wool in every other column, two pixels above and below it
    {
        Tiler fringed(rug_stack(0, 2), rich, tint, 3), plain(rug_stack(0, -1), rich, tint, 3);
        const TileMap m = block(4, 4, rich, 5, 0, 1, 1, 1, 2, 2);  // the rug: from pixel 16 to 79 each way
        const Image with = fringed.assemble(m), without = plain.assemble(m);
        CHECK(differing_pixels(with, fringed.render(m)) == 0, "a rug with a fringe: tiles and the whole map differ");
        const std::set<uint32_t> wool = colours_of("carpet", tint, 2);
        long threads = 0, misplaced = 0, not_wool = 0;
        for (int y = 0; y < with.height; ++y)
            for (int x = 0; x < with.width; ++x) {
                if (with.get(x, y) == without.get(x, y)) continue;
                ++threads;
                const bool above = y == 14 || y == 15, below = y == 80 || y == 81;
                misplaced += (x & 1) || x < 16 || x > 79 || !(above || below);
                not_wool += wool.count(with.get(x, y)) == 0;
            }
        CHECK(threads == 4 * 32 && misplaced == 0 && not_wool == 0, "the fringe: %ld pixels, %ld out of place, %ld not of wool", threads, misplaced, not_wool);
    }

    // ---- designs: a ground shows the one it names; left to the seed, grounds that follow each other in the stack differ
    {
        const TileMap m = block(2, 2, rich, 5, 0, 1, 1, 1, 1, 1);  // the smallest rug: one corner
        std::vector<Image> designs;
        for (int d = 0; d < kCarpetDesigns; ++d) {
            Tiler tiler(rug_stack(d, -1), rich, tint, 3);
            designs.push_back(tiler.assemble(m));
        }
        for (int a = 0; a < kCarpetDesigns; ++a)
            for (int b = a + 1; b < kCarpetDesigns; ++b)
                CHECK(differing_pixels(designs[static_cast<std::size_t>(a)], designs[static_cast<std::size_t>(b)]) > 200, "designs %d and %d look alike", a, b);
        const auto which = [&](const Image& img) {
            int found = -1;
            for (int d = 0; d < kCarpetDesigns; ++d)
                if (differing_pixels(img, designs[static_cast<std::size_t>(d)]) == 0) found = found < 0 ? d : kCarpetDesigns;
            return found;
        };
        Tiler chosen(rug_stack(-1, -1), rich, tint, 3);
        const int first = which(chosen.assemble(m));
        CHECK(first >= 0 && first < kCarpetDesigns, "the seed's choice is none of the designs");
        // the same rug one place further up the stack
        std::vector<Ground> taller = rug_stack(-1, -1);
        taller.insert(taller.begin() + 1, taller[0]);
        taller[1].label = "more boards";
        Tiler shifted(taller, rich, tint, 3);
        TileMap m2 = m;
        for (uint8_t& t : m2.ground) t = static_cast<uint8_t>(t == 1 ? 2 : 0);
        const int second = which(shifted.assemble(m2));
        CHECK(second == (first + 1) % kCarpetDesigns, "one place up the stack the seed chooses design %d after %d", second, first);
        std::set<int> by_seed;
        for (uint64_t seed = 1; seed <= 8; ++seed) {
            // (the seed lays out the boards and the dye of the wool as well: compare with rugs of the same seed)
            Tiler tiler(rug_stack(-1, -1), rich, tint, seed);
            const Image img = tiler.assemble(m);
            for (int d = 0; d < kCarpetDesigns; ++d) {
                Tiler named(rug_stack(d, -1), rich, tint, seed);
                if (differing_pixels(img, named.assemble(m)) == 0) by_seed.insert(d);
            }
        }
        CHECK(by_seed.size() >= 3, "eight seeds choose %zu designs", by_seed.size());
    }
}
