// Checks of houses that the suites of houses (test_tiles_houses.cpp) and of architectures
// (test_tiles_architecture_houses.cpp) share: what holds of a house as it is drawn, and of every house that
// check_building passes. (The rules of a plan itself are in ../src/tiles/architecture_rules.cpp, where the generator
// of architectures tries its records on them too: house_volumes_broken, house_door_broken, house_mirror_broken,
// house_lights_broken, house_dormers_broken.) Each gives what is wrong, or nothing.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../src/tiles/buildings_internal.hpp"
#include "spritegen/tiles.hpp"

namespace house_checks {

using namespace spritegen;
using namespace spritegen::tiles;

// A settled house drawn at 16, 24 and 32 pixels: its picture is its rectangle with its reach about it; at 24 pixels it
// comes out the same twice; nothing is drawn at the edge of its picture (its shadow, its smoke and its chimney are all
// inside the reach), nothing to the west of its rectangle, nothing far below it (`far_below` tiles below its front
// edge: the houses these suites have always drawn keep their shadows within a tile and a half, and the reach is two);
// its openings are where they are at 32, scaled; and settled anew it does not change (its choices do not depend on
// the size of the tiles).
inline std::string house_drawn_broken(const Building& d, const Tint& tint, uint64_t map_seed, int weather = 1, int frame = 3, double far_below = 1.5) {
    const auto same = [](const Image& a, const Image& b) { return a.width == b.width && a.height == b.height && a.rgba == b.rgba; };
    const std::vector<BuildingOpening> open32 = building_openings(d, map_seed);
    for (const int T : {16, 24, 32}) {
        const std::string at = "at " + std::to_string(T) + " pixels: ";
        const int M = building_reach(T), W = T * d.w, H = T * d.h;
        const Image img = draw_building(d, tint, map_seed, weather, frame, T);
        if (img.width != W + 2 * M || img.height != H + 2 * M) return at + "the picture is " + std::to_string(img.width) + " x " + std::to_string(img.height);
        if (T == 24 && !same(img, draw_building(d, tint, map_seed, weather, frame, T))) return at + "it is not drawn the same way twice";
        long edge = 0, west = 0, below = 0;
        for (int y = 0; y < img.height; ++y)
            for (int x = 0; x < img.width; ++x) {
                if ((img.get(x, y) >> 24) == 0) continue;
                edge += x == 0 || y == 0 || x == img.width - 1 || y == img.height - 1;
                west += x < M;
                below += y >= M + H + static_cast<int>(far_below * T);
            }
        if (edge != 0 || west != 0 || below != 0)
            return at + std::to_string(edge) + " pixels at the edge of its picture, " + std::to_string(west) + " west of its rectangle, " + std::to_string(below) + " far below it";
        const std::vector<BuildingOpening> o = building_openings(d, map_seed, T);
        if (o.size() != open32.size()) return at + std::to_string(o.size()) + " openings, " + std::to_string(open32.size()) + " at 32";
        int moved = 0;
        for (std::size_t k = 0; k < o.size(); ++k) {
            const auto off = [&](int a32, int a) { return std::abs(a * 32 - a32 * T); };
            moved += o[k].door != open32[k].door || off(open32[k].x0 + open32[k].x1, o[k].x0 + o[k].x1) > 2 * 32 || off(open32[k].y0 + open32[k].y1, o[k].y0 + o[k].y1) > 2 * 32;
        }
        if (moved != 0) return at + std::to_string(moved) + " openings are not where they are at 32";
    }
    if (!(settled(d, map_seed) == d)) return "settled anew it changes";
    return "";
}

// A settled house that is its own mirror image, drawn at 16 pixels: its solid pixels are their own mirror image about
// its axis (its smoke and its shadow are not solid; a house whose smoke rises leans with the wind).
inline std::string house_mirror_drawn_broken(const Building& s, const building_detail::HousePlan& P, const Tint& tint, uint64_t map_seed) {
    const Image img = draw_building(s, tint, map_seed, 1, 0, 16);
    const int M = building_reach(16), axis2 = 2 * M + static_cast<int>(std::lround(2 * P.axis * 16));
    long odd = 0, solid = 0;
    for (int y = 0; y < img.height; ++y)
        for (int x = 0; x < img.width; ++x) {
            const bool here = (img.get(x, y) >> 24) == 255;
            solid += here;
            const int mx = axis2 - 1 - x;
            const bool there = mx >= 0 && mx < img.width && (img.get(mx, y) >> 24) == 255;
            odd += here != there;
        }
    if (solid > 0 && odd == 0) return "";
    return "drawn at 16 pixels, " + std::to_string(odd) + " of " + std::to_string(solid) + " solid pixels are without their mirror image";
}

// Every rectangle a house may have, every choice of plan, shape, storeys and more parts (each given, or left to the
// seed; at most two of the four left), `seeds` seeds, in an architecture: what check_building passes is laid out as it
// was settled (its plan, as many more parts), every volume and the top of its chimney inside the rectangle on the
// screen. (Room counted with some parts and not with fewer would leave a house the seed settled without its plan.)
// `passed` counts the houses that check_building passes; what is given back says what is wrong with each of the others.
inline std::vector<std::string> houses_not_as_settled(int architecture, int seeds, int& passed) {
    std::vector<std::string> wrong;
    for (int w = 3; w <= 12; ++w)
        for (int h = 4; h <= 10; ++h)
            for (int plan = -1; plan < 5; ++plan)
                for (int shape = -1; shape < 3; ++shape)
                    for (int storeys = -1; storeys < 2; ++storeys)
                        for (int adds = -1; adds < 4; ++adds)
                            for (int seed = 1; seed <= seeds; ++seed) {
                                if ((plan < 0) + (shape < 0) + (storeys < 0) + (adds < 0) > 2) continue;
                                Building b;
                                b.x = 2, b.y = 3, b.w = w, b.h = h;
                                b.plan = plan, b.shape = shape, b.storeys = storeys, b.adds = adds;
                                b.seed = static_cast<uint64_t>(seed) * 7919 + static_cast<uint64_t>(w * 31 + h);
                                b.architecture = architecture;
                                std::string why;
                                if (!check_building(b, 40, 40, why)) {
                                    if (why.find("needs") == std::string::npos && why.find("room for") == std::string::npos)
                                        wrong.push_back("a house " + std::to_string(w) + " x " + std::to_string(h) + " is refused, and the reason names nothing: " + why);
                                    continue;
                                }
                                ++passed;
                                const Building s = settled(b, 9);
                                const building_detail::HousePlan P = building_detail::plan_house(s);
                                const std::string broken = building_detail::house_volumes_broken(s, P);
                                if (!broken.empty())
                                    wrong.push_back("a house " + std::to_string(w) + " x " + std::to_string(h) + " (plan " + std::to_string(plan) + ", shape " + std::to_string(shape) + ", storeys " +
                                                    std::to_string(storeys) + ", adds " + std::to_string(adds) + ", seed " + std::to_string(seed) + ") passed, settled as plan " +
                                                    std::to_string(s.plan) + " with " + std::to_string(s.adds) + " more parts: " + broken);
                            }
    return wrong;
}

}  // namespace house_checks
