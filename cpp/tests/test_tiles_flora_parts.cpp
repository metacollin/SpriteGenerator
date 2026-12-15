// Tile generator checks for the kit of plants (see flora.hpp):
//  * flora_parts: every kind of part at every place, every kind in every form and in every colour, every body (each
//    section, run of the girth and top), every foot, every mark on a body and on a part, each in every colour that
//    turns with them: on tiles of 16, 24 and 32 pixels, top-down and from the side, on bare ground and in grass (and
//    in the snow, top-down): drawn, something of its own shows (pixels that are that part's, the body's, the foot's,
//    or in the colour of the mark), within its picture with a clear pixel around; and the same picture twice.
#include <cstring>
#include <string>
#include <vector>

#include "check.hpp"
#include "spritegen/tiles.hpp"
#include "spritegen/tiles/archetypes.hpp"
#include "spritegen/tiles/flora.hpp"

using namespace spritegen;
using namespace spritegen::tiles;

namespace {

long differing_pixels(const Image& a, const Image& b) {
    if (a.width != b.width || a.height != b.height) return -1;
    long diff = 0;
    for (std::size_t i = 0; i < a.rgba.size(); i += 4) diff += std::memcmp(&a.rgba[i], &b.rgba[i], 4) != 0;
    return diff;
}

bool border_clear(const Image& img) {
    for (int x = 0; x < img.width; ++x)
        if ((img.get(x, 0) >> 24) || (img.get(x, img.height - 1) >> 24)) return false;
    for (int y = 0; y < img.height; ++y)
        if ((img.get(0, y) >> 24) || (img.get(img.width - 1, y) >> 24)) return false;
    return true;
}

// What a case of the kit shows of its own: a line of what it bears, the body, the foot, or the colour of a mark.
enum class Own { part, body, foot, mark, floats };

struct Case {
    std::string name, lines;
    Own own;
    int line = 0;  // the `bears` line, for Own::part
};

PlantRecord read_case(const Case& c) {
    Records r;
    std::string why;
    const std::string text = "define plant " + c.name + "\n" + c.lines + "end\n";
    CHECK(read_records(text, r, why) && r.plants.size() == 1, "%s does not read: %s\n%s", c.name.c_str(), why.c_str(), text.c_str());
    return r.plants.empty() ? PlantRecord{} : r.plants[0];
}

}  // namespace

TEST_SUITE(flora_parts) {
    std::vector<Case> cases;
    const auto role = [](int k) { return std::string(role_name(static_cast<PlantRole>(k % kPlantRoles))); };
    // ---- every kind at every place, on a plain stem with a wheel of three arms
    const std::string stem = "height 0.9\nstem girth 0.1 taper 0.3\narms top 3 long 0.42 rise 20\nbark plain of pale bark\n";
    static const char* const kSizes[kPlantPartKinds] = {"wide 0.36 tall 0.28", "wide 0.42", "wide 0.34", "wide 0.3", "wide 0.36", "wide 0.13 tall 0.18", "wide 0.1 tall 0.3", "wide 0.16 tall 0.2",
                                                        "wide 0.08 long 0.32", "wide 0.4"};
    static const char* const kWhere[kPlantPlaces] = {"at top", "at tips", "along arms 2", "around stem 3", "at foot 4", "under"};
    for (int k = 0; k < kPlantPartKinds; ++k)
        for (int w = 0; w < kPlantPlaces; ++w) {
            const std::string kind = part_kind_name(static_cast<PlantPartKind>(k));
            cases.push_back({"kit " + kind + " " + std::to_string(w), stem + "bears " + kind + " " + kWhere[w] + " " + kSizes[k] + " of " + role(k * kPlantPlaces + w) + "\n", Own::part, 0});
        }
    // ---- every kind in every form, and in every colour
    for (int k = 2; k < kPlantPartKinds; ++k) {
        const PlantPartKind kind = static_cast<PlantPartKind>(k);
        for (int f = 0; f < part_forms(kind) && part_forms(kind) > 1; ++f)
            cases.push_back({"kit form " + std::to_string(k) + " " + std::to_string(f), stem + "bears " + part_kind_name(kind) + " at tips 2 " + kSizes[k] + " " + part_form_name(kind, f) + " of " + role(f) + "\n",
                             Own::part, 0});
    }
    for (int k = 0; k < kPlantPartKinds; ++k)
        for (int c = 0; c < kPlantRoles; ++c)
            cases.push_back({"kit colour " + std::to_string(k) + " " + std::to_string(c), "height 0.6\nstem girth 0.1 taper 0.3\nbark plain of pale bark\nbears " + std::string(part_kind_name(static_cast<PlantPartKind>(k))) +
                                                                                    " at top " + kSizes[k] + " of " + role(c) + "\n",
                             Own::part, 0});
    // ---- every body: each section, run and top, in a colour that turns
    static const char* const kBodies[] = {"stem girth 0.3 taper 0.2\nsection round\ntop round\n", "stem girth 0.3 taper 0.2\nsection square\n", "stem girth 0.3 taper 0.2\nsection flat twist 0.5\n",
                                          "stem girth 0.3 taper 0.2\nsection ribbed 8\n", "stem girth 0.3 taper 0.2\nsection hollow\n", "stem girth 0.3 taper 0.2\nsection hollow 0.6 inside glow\n",
                                          "stem girth 0.32 taper 0.1\nsection pads 4\n", "stem girth 0.28 taper 0.1\nsection pads 3 fork\n", "stem girth 0.3 taper 0.2 beads 6\n",
                                          "stem girth 0.3 taper 0.2 beads 5 spindles\nsection square\n", "stem girth 0.34 taper 0.2 drums 4 by 0.8\n", "stem girth 0.34 taper 0 waist 0.35\nsection ribbed 6\n",
                                          "stem girth 0.16 taper 0 club 2.6\n", "stem girth 0.3\nsection square\ntop point\n", "stem girth 0.3\nsection square\ntop round\n",
                                          "stem girth 0.3\nsection square\ntop flat\n", "stem girth 0.3\nsection square\ntop open\n", "stem girth 0.3\narms whorls 1 of 3 long 0.4 square up 0.3 section square\n"};
    int b = 0;
    for (const char* body : kBodies) cases.push_back({"kit body " + std::to_string(b), "height 1.0\n" + std::string(body) + "bark plain of " + role(b + 2) + "\n", Own::body, 0}), ++b;
    // ---- every foot (of a stem that bears a cap); one that floats shows nothing of its own, and floats
    static const char* const kFeet[] = {"foot plain\n", "foot flared 1.2\n", "foot fins 5\n", "foot stilts 6 from 0.35\n", "foot bulb 2.6\n", "foot mound 0.8 of moss\n", "foot floats 0.3\n"};
    for (int f = 0; f < kFootKinds; ++f) {
        const Own own = f <= 1 ? Own::body : (f == kFootKinds - 1 ? Own::floats : Own::foot);
        cases.push_back({"kit foot " + std::to_string(f), "height 1.0\nstem girth 0.16 taper 0.3\nbears cap at top wide 0.5 of red\nbark plain of " + role(f + 4) + "\n" + kFeet[f], own, 0});
    }
    // ---- every mark: on a built body, on a painted one, on a part, on a mass, in colours that turn
    for (int m = 1; m < kMarkKinds; ++m) {
        const std::string mark = mark_name(static_cast<MarkKind>(m));
        cases.push_back({"kit mark built " + std::to_string(m), "height 0.9\nstem girth 0.34 taper 0.1\nsection round\ntop round\nbark plain of pale bark\nmarks " + mark + " in " + role(m + 5) + "\n", Own::mark, 0});
        cases.push_back({"kit mark painted " + std::to_string(m), "height 1.2\nstem girth 0.2 taper 0.1\nbark plain of bark\nmarks " + mark + " in " + role(m + 6) + "\n", Own::mark, 0});
        cases.push_back({"kit mark part " + std::to_string(m), "height 0.6\nstem girth 0.1\nbark plain of bark\nbears cap at top wide 0.8 tall 0.35 marks " + mark + " in " + role(m + 7) + " of flesh\n", Own::mark, 0});
        cases.push_back({"kit mark mass " + std::to_string(m), "height 0.6\nstem girth 0.1\nbark plain of bark\nbears mass at top wide 0.9 tall 0.7 marks " + mark + " in " + role(m + 8) + " of leaf\n", Own::mark, 0});
    }
    long pictures = 0;
    int index = 0;
    for (const Case& c : cases) {
        const PlantRecord p = read_case(c);
        const Tint tint{0, 1, 0};
        const int i = index++ % kIndividuals;
        // (the cases of colour on the smallest and the largest tiles top-down; the others everywhere)
        const bool colour = c.name.find("colour") != std::string::npos;
        for (const int tile : {16, 24, 32}) {
            if (colour && tile == 24) continue;
            for (const View view : {View::top, View::side}) {
                if (colour && view == View::side) continue;
                for (const uint8_t dress : {kOnBare, kOnGrass, kOnSnow}) {
                    if ((dress == kOnSnow && view == View::side) || (colour && dress != kOnBare)) continue;
                    const PlantPicture q = draw_plant(p, tint, 3, i, view, tile, dress);
                    ++pictures;
                    const std::string who = c.name + ", individual " + std::to_string(i) + " on tiles of " + std::to_string(tile) + (view == View::top ? " top-down" : " from the side") +
                                            (dress == kOnBare ? "" : (dress == kOnGrass ? ", in grass" : ", in snow"));
                    const char* const w = who.c_str();
                    CHECK(q.image.width > 2 && q.image.height > 2, "%s: nothing is drawn", w);
                    CHECK(border_clear(q.image), "%s: something is drawn on the border of its picture", w);
                    switch (c.own) {
                        case Own::part: CHECK(!q.part_px.empty() && q.part_px[static_cast<std::size_t>(c.line)] > 0, "%s: nothing of what it bears shows", w); break;
                        case Own::body: CHECK(q.body_px > 0, "%s: nothing of its body shows", w); break;
                        case Own::foot: CHECK(q.foot_px > 0, "%s: nothing of its foot shows", w); break;
                        case Own::mark: CHECK(q.mark_px > 0, "%s: nothing of its mark shows", w); break;
                        case Own::floats: CHECK(q.floats && q.foot_px == 0 && q.body_px > 0, "%s: it does not float (or something of a foot shows)", w); break;
                    }
                    // the same twice (one dress in three)
                    if (dress == kOnBare) CHECK(differing_pixels(q.image, draw_plant(p, tint, 3, i, view, tile, dress).image) == 0, "%s: another picture the second time", w);
                }
            }
        }
    }
    CHECK(cases.size() >= 280 && pictures >= 2300, "%zu cases, %ld pictures", cases.size(), pictures);
    if (sgtest::print_mode()) std::printf("flora_parts: %zu cases of the kit, %ld pictures looked at\n", cases.size(), pictures);
}
