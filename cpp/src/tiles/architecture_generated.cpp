// Tile generator: architectures from a seed (see architecture.hpp).
//
// A seed draws leanings, each a number from 0 to 1, and the record is worked
// out from them over the whole of the ranges a record may use: a pitch from
// nearly flat to very steep, storeys from low to very tall, eaves from none
// to far out, windows from slits to large panes, thin and broad houses,
// towers from stubs to tall spires, one chimney or many. Nothing is held back
// for its looks. A number gives way only to soundness: where a rectangle four
// tiles high must take a house with its roof on the screen, the pitch, the
// storey and the chimney share that room in an order the seed draws; where a
// rectangle three tiles wide must take a house under its eaves, the eaves and
// the widths of the openings share it the same way; a door fits under its
// storey and half of it shows under the eaves, a window fits under its
// storey and in its bay. Every length lands on the grid that keeps a front
// its own mirror image on tiles of 16 pixels (sixteenths, pitches and shares
// in steps of 0.05).
//
// What is made is tried (try_architecture). If it fails, what takes room (the
// pitch, the storeys, the eaves, the chimney, the depth, the towers) is
// calmed a quarter of the way toward the classic numbers, a round at a time,
// and the record is worked out again, so that it stays in one piece; if that
// is not enough, the seed draws again from a fork.
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "architecture_internal.hpp"
#include "spritegen/rng.hpp"
#include "spritegen/tiles/archetypes.hpp"

namespace spritegen::tiles {

namespace {

using Rec = ArchitectureRecord;

double to4(double v) { return std::round(v * 4.0) / 4.0; }
double to8(double v) { return std::round(v * 8.0) / 8.0; }
double to16(double v) { return std::round(v * 16.0) / 16.0; }
double to20(double v) { return std::round(v * 20.0) / 20.0; }
double to32(double v) { return std::round(v * 32.0) / 32.0; }
double down4(double v) { return std::floor(v * 4.0 + 1e-9) / 4.0; }
double down8(double v) { return std::floor(v * 8.0 + 1e-9) / 8.0; }
double down16(double v) { return std::floor(v * 16.0 + 1e-9) / 16.0; }
double down20(double v) { return std::floor(v * 20.0 + 1e-9) / 20.0; }
double up4(double v) { return std::ceil(v * 4.0 - 1e-9) / 4.0; }
double up8(double v) { return std::ceil(v * 8.0 - 1e-9) / 8.0; }
double up16(double v) { return std::ceil(v * 16.0 - 1e-9) / 16.0; }
double mix(double a, double b, double t) { return a + (b - a) * t; }

// A leaning: a draw pushed away from the middle, so that an architecture is steep or shallow, tall or low, rather than
// something between (a quarter of the draws stay within a quarter of the middle).
double leaning(double u) {
    const double d = 2 * u - 1;
    return 0.5 + (d < 0 ? -0.5 : 0.5) * std::sqrt(std::fabs(d));
}
// A number of a range by a draw: from its least through the classic number (at a half) to its most.
double span(double t, double least, double classic, double most) { return t < 0.5 ? mix(least, classic, 2 * t) : mix(classic, most, 2 * t - 1); }
// One of n, by a draw.
int pick(double u, int n) { return std::min(n - 1, static_cast<int>(u * n)); }

// The draws of a seed, in their order: what each is for.
enum Draw : std::size_t {
    kRoof, kRoofOther, kRoofShare, kRoofSecond, kSteep, kThick, kEaves, kTall, kUpper, kFirst, kOpeningsFirst,
    kChimney, kChimneyDeep, kChimneyRise, kChimneys, kSecond, kSmoke,
    kDeep, kMost, kMostTwo, kWidth, kGarden, kDoor, kDoorWide, kPlinth, kSize, kForm, kUpperForm, kSill, kUpperSill, kApart, kClear, kFull, kPairs, kAside,
    kSlit, kSlitHigh, kSlitSill,
    kWingWide, kWingWider, kWingOut, kWingMore, kWingDoor, kWingLower,
    kBehindWide, kBehindWider, kBehindBack, kBehindMore, kBehindFar, kBehindLower,
    kAnnexWide, kAnnexWider, kAnnexDepth, kAnnexBack, kAnnexLean, kPorchWide, kPorchOut,
    kAddition, kOftenBehind, kOftenAnnex, kOftenPorch, kOftenTurret,
    kStout, kTowerWider, kCone, kTowerRise, kTowerMore, kRound, kTurretStout, kTurretWider, kTurretRise, kTurretMore,
    kDormers, kDormerWide, kDormerHigh, kDormerGap, kDormerMost,
    kQuoins, kBrickQuoins, kCourses, kPlinths, kSills, kShutters, kBoxes, kWingStone, kAnnexBoards, kAnnexShakes, kTowerStone, kTowerSlate,
    kTwo, kPlan, kPlanOther, kPlanShare, kPlanSecond, kPlanRest, kShape, kShapeOther, kShapeShare, kShapeSecond, kShapeRest,
    kWall, kWallOther, kWallShare, kWallSecond, kWallRest, kAdds, kOverDoor, kStoneHead, kBrickHead,
    kWallThick, kMerlon, kGate, kWallFirst,
    kDraws
};
using Draws = std::array<double, kDraws>;

const char* const kRoofNames[4] = {"shakes", "slate", "pantiles", "thatch"};
const char* const kWallNames[4] = {"timber", "stone", "brick", "boards"};
const char* const kPlanWords[5] = {"plain blocks", "ells", "tees", "courts open to the street", "towers"};
const char* const kShapeWords[3] = {"gables along the street", "hips", "gables to the street"};

// What soundness asks of the proportions (see architecture.hpp): the least depth a house of the generator may have; how
// far under the top of a rectangle a roof stays; the least door and the least storey of the generator.
constexpr double kDepth = 1.0, kMargin = 1.0 / 64, kDoorLeast = 1.0, kStoreyLeast = 1.5, kPitchLeast = 0.1, kRiseLeast = 0.125;

// The record that a seed's draws make; `calm` (0 to 1) moves what takes room toward the classic numbers.
Rec build(const Draws& u, double calm) {
    const Rec classic;
    Rec r;
    Rec::House& h = r.house;
    const auto calmed = [&](double v, double c) { return mix(v, c, calm); };
    // ---- the roofings: toward one, or one and another
    {
        const int roof = pick(u[kRoof], 4), other = (roof + 1 + pick(u[kRoofOther], 3)) % 4;
        const bool two = u[kRoofSecond] < 0.7;
        const double share = to20(0.6 + 0.3 * u[kRoofShare]);
        r.weight.roof = {0, 0, 0, 0};
        r.weight.roof[static_cast<std::size_t>(roof)] = two ? share : 1.0;
        if (two) r.weight.roof[static_cast<std::size_t>(other)] = to20(1 - share);
    }
    h.thick = to32(calmed(span(u[kThick], 0.0625, classic.house.thick, 0.375), classic.house.thick));
    // ---- the chimney: thin or broad, low or tall; one or many
    r.chimney.w = to16(calmed(span(leaning(u[kChimney]), 0.1875, classic.chimney.w, 1.25), classic.chimney.w));
    r.chimney.d = to16(calmed(span(u[kChimneyDeep], 0.25, classic.chimney.d, 1.25), classic.chimney.d));
    {
        static const double kMost[6] = {1, 2, 2, 3, 4, 6};
        r.chimney.most = kMost[pick(u[kChimneys], 6)];
        r.chimney.second = to20(u[kSecond]);
        r.chimney.smoke = to20(u[kSmoke]);
    }
    // ---- what a rectangle four tiles high has room for: a house of one storey, as shallow as a house may be, with its
    // roof on the screen (a metre up is a tile's height, a metre back half of one: under a roof that rises less than
    // half its run the back of the eaves is what shows highest) and its chimney no more than half a tile above it. The
    // pitch, the storey and the rise of the chimney share that room: in the order the seed draws, each takes what it
    // wants of what the others, at their least, leave. The main block is as deep at the least as they then let it be.
    const double eaves_drawn = to16(calmed(span(leaning(u[kEaves]), 0, classic.house.eaves, 0.75), classic.house.eaves));
    {
        const double pitch_wanted = to20(calmed(span(leaning(u[kSteep]), kPitchLeast, classic.house.pitch, 3.0), classic.house.pitch));
        const double storey_wanted = to16(calmed(span(leaning(u[kTall]), kStoreyLeast, classic.house.storey, 3.5), classic.house.storey));
        const double rise_wanted = to16(calmed(span(leaning(u[kChimneyRise]), kRiseLeast, classic.chimney.rise, 3.0), classic.chimney.rise));
        const double roof_room = 4 - kMargin - h.thick, chimney_room = 4.5 - kMargin - h.thick - r.chimney.d / 4;
        // (the rows a roof takes above the top of the walls of a block so deep: to its ridge, or to the back of its eaves)
        const auto rows = [&](double pitch, double depth) { return std::max(depth * (0.25 + pitch / 2), depth / 2 + eaves_drawn * (0.5 - pitch)); };
        double pitch = kPitchLeast, storey = kStoreyLeast, rise = kRiseLeast;
        static const int kOrders[6][3] = {{0, 1, 2}, {0, 2, 1}, {1, 0, 2}, {1, 2, 0}, {2, 0, 1}, {2, 1, 0}};
        const int* order = kOrders[pick(u[kFirst], 6)];
        for (int k = 0; k < 3; ++k) {
            const double run = 0.25 + pitch / 2;  // (the rows a roof rises for each metre of depth under it)
            if (order[k] == 0) pitch = std::clamp(down20(2 * (std::min(roof_room - storey, chimney_room - storey - rise) / kDepth - 0.25)), kPitchLeast, pitch_wanted);
            if (order[k] == 1) storey = std::clamp(down16(std::min(roof_room - rows(pitch, kDepth), chimney_room - rise - kDepth * run)), kStoreyLeast, storey_wanted);
            if (order[k] == 2) rise = std::clamp(down16(chimney_room - storey - kDepth * run), kRiseLeast, rise_wanted);
        }
        // (a roof that is nearly flat under eaves far out: the storey leaves the back of the eaves its room)
        storey = std::max(kStoreyLeast, std::min(storey, down16(roof_room - rows(pitch, kDepth))));
        h.pitch = pitch, h.storey = storey, r.chimney.rise = rise;
        // the main block: shallow or deep at the least, as that rectangle lets it be
        const double run = 0.25 + pitch / 2;
        const double wanted = calmed(span(leaning(u[kDeep]), kDepth, classic.main.least, 5.0), classic.main.least);
        const double flat = pitch < 0.5 ? 2 * (roof_room - storey - eaves_drawn * (0.5 - pitch)) : wanted;
        r.main.least = std::clamp(down8(std::min({wanted, flat, (roof_room - storey) / run, (chimney_room - storey - rise) / run})), kDepth, 5.0);
        r.main.most = std::min(8.0, to4(r.main.least + span(u[kMost], 0, 2, 4)));
        r.main.two = std::max(r.main.least, to4(mix(r.main.least, r.main.most, span(u[kMostTwo], 0.25, 0.875, 1))));
        r.chimney.d = std::min(r.chimney.d, r.main.least);
    }
    const double pitch = h.pitch;
    // (the upper floor is low or tall of its own, whatever the ground floor is: a house has two storeys only where its
    // rectangle has room for both)
    h.upper = to16(calmed(span(leaning(u[kUpper]), 1.25, classic.house.upper, 3.5), classic.house.upper));
    // ---- what a rectangle three tiles wide has room for: a house under its eaves, its front wide enough for its door
    // and the wall the door needs either side (a place for a window needs as much: half its window and an eighth). The
    // eaves and the openings share that room: the one the seed draws first takes what it wants. And half of the door,
    // at its least, shows under the eaves.
    const double door_wanted = to16(span(u[kDoorWide], 0.5, classic.house.door_w, 2.0));
    const double wide_wanted = to16(span(leaning(u[kSize]), 0.1875, 0.5625, 2.0));
    {
        const double eaves_wanted = std::min(eaves_drawn, down16((h.storey - kDoorLeast / 2) / (0.5 + pitch)));
        if (u[kOpeningsFirst] < 0.5) {
            // the eaves first: the front that is left holds the door and a window
            h.eaves = eaves_wanted;
            const double half = down4(3 - 2 * h.eaves) / 2;
            h.door_w = std::min(door_wanted, down16(2 * (half - 0.0625)));
            h.window_w = std::min(wide_wanted, down16(2 * (half - 0.125)));
        } else {
            h.door_w = door_wanted, h.window_w = wide_wanted;
            const double need = up4(2 * std::max({0.25, h.door_w / 2 + 0.0625, h.window_w / 2 + 0.125}));
            h.eaves = std::min(eaves_wanted, down16((3 - need) / 2));
        }
        r.upper.window_w = h.window_w;
        h.clear = std::min(down4(3 - 2 * h.eaves) / 2, std::max(up16(h.window_w / 2 + 0.125), to16(span(u[kClear], 0.25, classic.house.clear, 1.5))));
        const double door_clear = std::max(h.clear, h.door_w / 2 + 0.0625);
        r.main.width = std::clamp(to4(span(leaning(u[kWidth]), 1.5, classic.main.width, 3.0)), up4(2 * door_clear), std::max(up4(2 * door_clear), down4(3 - 2 * h.eaves)));
        r.main.garden = to4(span(leaning(u[kGarden]), 0, classic.main.garden, 8));
    }
    // ---- the door and the windows: under their storeys (and the door under the edge of the eaves where they leave a
    // door its least height there)
    h.door_h = std::clamp(to16(span(u[kDoor], kDoorLeast, classic.house.door_h, 3.0)), kDoorLeast, std::max(kDoorLeast, down16(std::min(h.storey - 0.25, h.storey - pitch * h.eaves))));
    h.plinth = std::min(to16(span(u[kPlinth], 0, classic.house.plinth, 0.75)), h.storey - 0.625);
    {
        // a window as high as the seed leans, or as its storey has room for above the plinth; its sill low or high in
        // the room that is left
        const double high = span(leaning(u[kForm]), 0.25, classic.house.window_h, 3.0);
        const auto place = [&](double storey, double low, double wanted, double at, double& sill, double& height) {
            height = std::clamp(down16(std::min(wanted, storey - 0.25 - low)), 0.25, 3.0);
            sill = std::min(2.5, to16(mix(low, std::max(low, storey - 0.25 - height), at)));
            if (sill + height + 0.25 > storey + 1e-9) sill = low;
        };
        place(h.storey, h.plinth + 0.125, high, span(u[kSill], 0, 0.35, 1), h.sill, h.window_h);
        place(h.upper, 0.125, high * span(u[kUpperForm], 0.6, 0.9, 1.2), span(u[kUpperSill], 0, 0.35, 1), r.upper.sill, r.upper.window_h);
        r.upper.sill = std::min(r.upper.sill, 2.0);
        // close together or wide apart: a bay holds its window and a quarter of wall, and shutters if the town has them
        r.dress.shutters = to20(leaning(u[kShutters]));
        h.bay = up8(std::max(span(leaning(u[kApart]), 0.5, classic.house.bay, 3.0), h.window_w + (r.dress.shutters >= 0.5 ? 0.45 : 0.25)));
        const double full = leaning(u[kFull]);
        h.full = full < 0.5 ? 0.0 : to20(2 * full - 1);
        h.pairs = to20(leaning(u[kPairs]));
        const double aside = to20(leaning(u[kAside]));
        r.weight.front = {to20(1 - aside), aside};
    }
    // ---- wings, a wing behind, an annex, a porch
    r.wing.width = std::max(up4(h.door_w + 0.125), to4(span(u[kWingWide], 1.0, classic.wing.width, 4.0)));
    r.wing.wider = to4(span(u[kWingWider], 0, classic.wing.wider, 3));
    r.wing.out = to4(span(leaning(u[kWingOut]), 0.5, classic.wing.out, 4));
    r.wing.more = to4(span(u[kWingMore], 0, classic.wing.more, 5));
    r.wing.door = to20(u[kWingDoor]);
    r.wing.lower = to20(u[kWingLower]);
    r.behind.width = to4(span(u[kBehindWide], 1.0, classic.behind.width, 4.0));
    r.behind.wider = to4(span(u[kBehindWider], 0, classic.behind.wider, 3));
    r.behind.back = to4(span(u[kBehindBack], 0.5, classic.behind.back, 4.0));
    r.behind.more = to4(span(u[kBehindMore], 0, classic.behind.more, 4));
    r.behind.far = to4(span(u[kBehindFar], 2, classic.behind.far, 10));
    r.behind.lower = to20(u[kBehindLower]);
    r.annex.width = to4(span(u[kAnnexWide], 0.75, classic.annex.width, 3));
    r.annex.wider = to4(span(u[kAnnexWider], 0, classic.annex.wider, 2));
    r.annex.depth = to4(span(u[kAnnexDepth], 1, classic.annex.depth, 5));
    r.annex.back = to4(span(u[kAnnexBack], 0, classic.annex.back, 2));
    r.annex.lean = to20(u[kAnnexLean]);
    r.porch.width = std::max(up8(h.door_w + 0.375), to8(span(u[kPorchWide], 0.75, classic.porch.width, 3)));
    r.porch.out = to4(span(u[kPorchOut], 0.5, classic.porch.out, 3));
    {
        // one kind of addition comes first; each of the others often or seldom
        const int first = pick(u[kAddition], 4);
        r.behind.often = first == 0 ? 1.0 : to20(leaning(u[kOftenBehind]));
        r.annex.often = first == 1 ? 1.0 : to20(leaning(u[kOftenAnnex]));
        r.porch.often = first == 2 ? 1.0 : to20(leaning(u[kOftenPorch]));
        r.turret.often = first == 3 ? 1.0 : to20(leaning(u[kOftenTurret]));
    }
    // ---- towers and turrets: stubs or tall, stout or thin, under low caps or tall spires; their slits
    const double stout = leaning(u[kStout]);
    {
        r.tower.radius = to8(calmed(span(stout, 0.5, classic.tower.radius, 2.0), classic.tower.radius));
        r.tower.wider = to8(span(u[kTowerWider], 0, classic.tower.wider, 1.0));
        r.tower.pitch = to4(calmed(span(leaning(u[kCone]), 0.25, classic.tower.pitch, 6.0), classic.tower.pitch));
        r.tower.rise = to8(calmed(span(leaning(u[kTowerRise]), 0, classic.tower.rise, 5.0), classic.tower.rise));
        r.tower.more = to8(span(u[kTowerMore], 0, classic.tower.more, 3.0));
        r.tower.round = to20(leaning(u[kRound]));
        r.tower.slit_w = to16(span(u[kSlit], 0.125, classic.tower.slit_w, 0.5));
        r.tower.slit_sill = std::max(h.plinth + 0.125, to16(span(u[kSlitSill], 0.25, classic.tower.slit_sill, 2.0)));
        if (h.storey - 0.125 - r.tower.slit_sill < 0.25) r.tower.slit_sill = std::max(h.plinth + 0.125, down16(h.storey - 0.375));
        r.tower.slit_h =
            std::clamp(down16(std::min({span(u[kSlitHigh], 0.25, classic.tower.slit_h, 2.0), h.storey - r.tower.slit_sill - 0.125, h.upper - r.upper.sill - 0.125})), 0.25, 2.0);
        r.turret.radius = std::max(up16(r.tower.slit_w / 2 + 0.125), to16(calmed(span(leaning(u[kTurretStout]), 0.3125, classic.turret.radius, 1.0), classic.turret.radius)));
        r.turret.wider = to16(span(u[kTurretWider], 0, classic.turret.wider, 0.5));
        r.turret.rise = to8(calmed(span(leaning(u[kTurretRise]), 0, classic.turret.rise, 3.0), classic.turret.rise));
        r.turret.more = to8(span(u[kTurretMore], 0, classic.turret.more, 2.0));
    }
    // ---- dormers: small or large, in long rows or none, clear of each other
    {
        static const double kMost[6] = {1, 3, 5, 5, 8, 12};
        r.dormer.often = to20(leaning(u[kDormers]));
        r.dormer.w = to16(span(leaning(u[kDormerWide]), 0.375, classic.dormer.w, 1.5));
        r.dormer.h = to16(span(u[kDormerHigh], 0.25, classic.dormer.h, 1.25));
        r.dormer.gap = std::clamp(up8(std::max(span(u[kDormerGap], 0.75, classic.dormer.gap, 4.0), r.dormer.w + 2 * h.eaves + 0.125)), 0.75, 4.0);
        r.dormer.most = kMost[pick(u[kDormerMost], 6)];
    }
    // ---- the dress and the materials of the parts: a town has a piece of dress, or has it not
    r.dress.quoins = to20(leaning(u[kQuoins]));
    r.dress.brick_quoins = to20(leaning(u[kBrickQuoins]));
    r.dress.courses = to20(leaning(u[kCourses]));
    r.dress.plinths = to20(leaning(u[kPlinths]));
    r.dress.sills = to20(leaning(u[kSills]));
    r.dress.boxes = to20(u[kBoxes]);
    r.parts.wing_stone = to20(u[kWingStone]);
    r.parts.annex_boards = to20(u[kAnnexBoards]);
    r.parts.annex_shakes = to20(u[kAnnexShakes]);
    r.parts.tower_stone = to20(leaning(u[kTowerStone]));
    r.parts.tower_slate = to20(leaning(u[kTowerSlate]));
    // ---- the weights: toward one or two of each
    {
        const double two = to20(leaning(u[kTwo]));
        r.weight.storeys = {to20(1 - two), two};
        const auto lean = [&](std::size_t n, double* w, Draw first, double least, double span_, double second_least, double second_span) {
            const int a = pick(u[first], static_cast<int>(n)), b = (a + 1 + pick(u[first + 1], static_cast<int>(n) - 1)) % static_cast<int>(n);
            for (std::size_t k = 0; k < n; ++k) {
                // (each of the rest: a little, or none)
                const double rest = static_cast<double>((static_cast<uint64_t>(u[first + 4] * 4096) >> k) & 1) * 0.05;
                w[k] = static_cast<int>(k) == a ? to20(least + span_ * u[first + 2]) : (static_cast<int>(k) == b ? to20(second_least + second_span * u[first + 3]) : rest);
            }
        };
        lean(5, r.weight.plan.data(), kPlan, 0.5, 0.2, 0.2, 0.1);
        lean(3, r.weight.shape.data(), kShape, 0.6, 0.25, 0.1, 0.2);
        lean(4, r.weight.wall.data(), kWall, 0.55, 0.2, 0.2, 0.1);
        static const double kAddsOf[5][4] = {{0.9, 0.1, 0, 0}, {0.5, 0.4, 0.1, 0}, {0.2, 0.4, 0.3, 0.1}, {0.05, 0.35, 0.4, 0.2}, {0, 0.1, 0.3, 0.6}};
        const int adds = pick(u[kAdds], 5);
        for (std::size_t k = 0; k < 4; ++k) r.weight.adds[k] = kAddsOf[adds][k];
        const int over = pick(u[kOverDoor], 3), head = pick(u[kBrickHead], 3);
        for (std::size_t k = 0; k < 3; ++k) r.weight.door[k] = static_cast<int>(k) == over ? 0.6 : 0.2, r.weight.brick_head[k] = static_cast<int>(k) == head ? 0.6 : 0.2;
        const double lintel = to20(leaning(u[kStoneHead]));
        r.weight.stone_head = {lintel, to20(1 - lintel)};
    }
    // ---- the halls of its works, its town walls and the modules of its stations: after its houses, as far as the
    // rectangles that the sample scenes give them have room, and a town wall's shadow its reach
    {
        Rec::Hall& a = r.hall;
        // (a hall six tiles high has room for walls and a roof that keep storey + 1.25 pitch within 4.75)
        a.storey = std::clamp(to8(h.storey * 1.5), 2.5, 4.25);
        a.pitch = std::clamp(to20(pitch * 0.55), 0.2, std::max(0.2, down20((4.75 - a.storey) / 1.25)));
        a.tooth = std::clamp(to20(a.pitch + 0.3), 0.4, 2.0);
        a.office = std::clamp(to20(pitch * 0.9), 0.2, 2.0);
        a.lean = std::clamp(to20(a.pitch * 0.9), 0.2, 1.0);
        a.entrance = std::clamp(to20(pitch * 0.85), 0.3, 2.0);
        a.tall = std::min(6.0, a.storey + 1);
        a.bay = std::clamp(up8(h.bay), 0.75, 2.0);
        a.arch_w = std::clamp(to16(a.bay - 0.3125), 0.375, 1.5);
        // (its windows: a metre high at the least, between a sill and a head)
        a.arch_sill = std::min(to16(span(u[kSill], 0.25, classic.hall.arch_sill, 1.5)), down16((a.storey - 1) / 2));
        a.arch_head = std::min(to16(span(u[kUpperSill], 0.25, classic.hall.arch_head, 1.5)), down16(a.storey - 1 - a.arch_sill));
        a.door_w = to4(span(u[kDoorWide], 1.0, classic.hall.door_w, 3.0));
        a.door_h = std::clamp(down16(a.storey - 0.8125), 1.5, 3.5);
        Rec::Rampart& w = r.rampart;
        w.thick = calmed(to4(mix(1.0, 2.0, std::max(stout, u[kWallThick]))), classic.rampart.thick);
        w.merlon_w = to16(0.125 + 0.625 * stout * u[kMerlon]);
        w.merlon_h = to16(mix(0.125, 0.75, u[kMerlon]));
        w.step = up8(std::max(2 * w.merlon_w, w.merlon_w + 0.125));
        // The shadow of the east wall, and of a tower on it, within the reach (see check_architecture): stout towers
        // come first and the walls are as high as they leave them, thin ones after the walls.
        const double cast = std::max(w.merlon_h, 0.25);
        const auto tower_most = [&](double tall) { return down8(1.875 - 0.4 * (tall + 0.25 + cast) + w.thick / 2 + 0.375); };
        const auto tall_most = [&](double tower) { return down8((1.875 - (tower - 0.375) + w.thick / 2) / 0.4 - 0.25 - cast); };
        const double tower_wanted = to8(calmed(mix(1.0, 2.25, stout), classic.rampart.tower));
        const double height_wanted = std::clamp(to8(h.storey * 1.5), 1.5, 3.5), wall_most = down8(1.875 / 0.4 - w.merlon_h);
        if (stout >= 0.5) {
            w.tower = std::clamp(tower_wanted, 1.0, std::max(1.0, tower_most(2.0)));
            w.tall = std::max(2.0, std::min({height_wanted + 1, wall_most, tall_most(w.tower)}));
        } else {
            w.tall = std::max(2.0, std::min({height_wanted + 1, wall_most, tall_most(1.0)}));
            w.tower = std::clamp(tower_wanted, 1.0, std::max(1.0, tower_most(w.tall)));
        }
        w.height = std::min(height_wanted, w.tall);
        // The walled town of the sample scenes has a row of houses in its court, seven tiles below the top of the wall's
        // rectangle: the north wall stands as far down as lets the tops of its towers stand a tile and a half above
        // the rectangle. So the rise of the corner towers and the pitch of their roofs (that of the towers of the houses,
        // where there is room) share what the walls leave: the one the seed draws first takes what it wants.
        {
            const double rise_wanted = to8(calmed(mix(3.0, 0.5, stout), classic.rampart.rise)), pitch_wanted = r.tower.pitch;
            const double across = w.tower + 0.0625, room = 8.25 - w.tall - w.tower / 2 - 0.09375;
            const double rise_most = std::max(0.5, down8(8.375 - w.tall - w.merlon_h - w.tower));
            if (u[kWallFirst] < 0.5) {
                w.rise = std::clamp(rise_wanted, 0.5, std::max(0.5, std::min(rise_most, down8(room - 0.25 * across))));
                w.pitch = std::clamp(pitch_wanted, 0.25, std::max(0.25, down8((room - w.rise) / across)));
            } else {
                w.pitch = std::clamp(pitch_wanted, 0.25, std::max(0.25, down8((room - 0.5) / across)));
                w.rise = std::clamp(rise_wanted, 0.5, std::max(0.5, std::min(rise_most, down8(room - w.pitch * across))));
            }
        }
        w.above = to8(calmed(mix(2.5, 0.5, stout), classic.rampart.above));
        w.gate_w = to4(1.0 + 2.0 * u[kGate]);
        w.gate_h = std::clamp(to8(w.height * 0.7), 1.5, std::max(1.5, std::min(3.5, down8(w.height + w.above - 0.625))));
        // (a module four tiles high has room for walls of 2.75; a tall one is left to the rectangles that take it)
        r.mod.storey = std::clamp(to8(h.storey), 1.75, 2.75);
        r.mod.tall = std::min(5.0, to8(r.mod.storey + 0.75 + 1.5 * u[kUpper]));
    }
    return r;
}

// The two heaviest of a list of weights, as words: "stone and timber", "slate".
std::string leading(const double* w, std::size_t n, const char* const* names) {
    std::size_t a = 0, b = n;
    for (std::size_t k = 1; k < n; ++k)
        if (w[k] > w[a]) a = k;
    for (std::size_t k = 0; k < n; ++k)
        if (k != a && w[k] >= 0.1 && (b == n || w[k] > w[b])) b = k;
    return b == n ? std::string(names[a]) : std::string(names[a]) + " and " + names[b];
}

// A line about a record of the generator: what it leans toward.
std::string note_of(const Rec& r) {
    const Rec::House& h = r.house;
    std::string s = h.pitch >= 2.2 ? "very steep roofs of " : (h.pitch >= 1.3 ? "steep roofs of " : (h.pitch <= 0.3 ? "nearly flat roofs of " : (h.pitch <= 0.65 ? "shallow roofs of " : "roofs of ")));
    s += leading(r.weight.roof.data(), 4, kRoofNames);
    if (h.eaves >= 0.5) s += " whose eaves reach far out";
    else if (h.eaves >= 0.25) s += " with deep eaves";
    else if (h.eaves <= 0) s += " without eaves";
    else if (h.eaves <= 0.0625) s += " with hardly any eaves";
    s += ", " + leading(r.weight.shape.data(), 3, kShapeWords) + "; ";
    s += h.storey >= 2.75 ? "very tall walls of " : (h.storey >= 2.25 ? "tall walls of " : (h.storey <= 1.75 ? "low walls of " : "walls of "));
    s += leading(r.weight.wall.data(), 4, kWallNames);
    if (r.weight.storeys[1] >= 0.65) s += ", mostly two storeys";
    else if (r.weight.storeys[1] <= 0.35) s += ", mostly one storey";
    const double size = std::sqrt(h.window_w * h.window_h), form = h.window_h / h.window_w;
    s += "; ";
    if (h.window_w <= 0.3125 && form >= 2) s += "slits for windows";
    else if (form >= 1.6) s += size >= 0.9 ? "tall large windows" : "tall narrow windows";
    else if (form <= 0.75) s += size >= 0.9 ? "wide large windows" : "wide low windows";
    else s += size >= 0.9 ? "large windows" : (size <= 0.5 ? "small windows" : "windows");
    if (h.bay >= 1.75) s += " set far apart";
    else if (h.bay >= 1.375) s += " set wide apart";
    else if (h.bay <= 0.875) s += " close together";
    if (h.full >= 0.6) s += ", one in every bay";
    if (r.weight.front[1] >= 0.5) s += ", the doors to one side";
    s += "; " + leading(r.weight.plan.data(), 5, kPlanWords);
    if (r.weight.plan[4] >= 0.1) {
        const std::string girth = r.tower.radius >= 1.125 ? "stout " : (r.tower.radius <= 0.625 ? "thin " : "");
        const std::string cap = r.tower.pitch >= 3 ? " under tall spires" : (r.tower.pitch <= 1 ? " under low caps" : "");
        if (!girth.empty() || !cap.empty()) s += ", the " + girth + "towers" + cap;
    }
    const double often[4] = {r.behind.often, r.annex.often, r.porch.often, r.turret.often};
    static const char* const kAdditions[4] = {"wings behind", "annexes", "porches", "turrets"};
    if (r.weight.adds[0] < 0.5)
        for (std::size_t k = 0; k < 4; ++k)
            if (often[k] >= 1 && (often[(k + 1) % 4] < 1 || often[(k + 2) % 4] < 1 || often[(k + 3) % 4] < 1)) {
                s += std::string(", with ") + kAdditions[k];
                break;
            }
    if (r.chimney.most >= 3 && r.chimney.second >= 0.5) s += "; many chimneys";
    else if (r.chimney.rise >= 1.25) s += "; tall chimneys";
    if (r.dormer.often >= 0.7) s += r.dormer.most >= 8 ? "; dormers in long rows" : "; dormers";
    return s;
}

}  // namespace

GeneratedArchitecture generate_architecture(uint64_t seed) {
    return generate_architecture_tried(seed, [](const ArchitectureRecord& r, ArchitectureTrial& t) {
        t = try_architecture(r);
        return t.why();
    });
}

GeneratedArchitecture generate_architecture_tried(uint64_t seed, const std::function<std::string(const ArchitectureRecord&, ArchitectureTrial&)>& trial) {
    GeneratedArchitecture g;
    const std::string name = generated_name(seed);
    // (a trial goes by a name of its own: the generator's own name would ask for the record that is being made)
    const std::string trial_name = "trial of " + name;
    static const double kCalm[5] = {0, 0.25, 0.5, 0.75, 1};
    constexpr int kTries = 8;
    for (int attempt = 0; attempt < kTries; ++attempt) {
        FeatureRng rng = FeatureRng(seed, salt("generated architecture")).fork(static_cast<uint64_t>(attempt));
        Draws u;
        for (double& v : u) v = rng.uniform();
        for (int round = 0; round < 5; ++round) {
            Rec r = build(u, kCalm[round]);
            r.name = trial_name;
            std::string why = check_architecture(r);
            ArchitectureTrial t;
            if (why.empty()) why = trial(r, t);
            else why = "a record that cannot be built: " + why;
            if (!why.empty()) {
                if (g.why.empty()) g.why = why;
                continue;
            }
            r.name = name;
            r.note = note_of(r);
            g.record = r;
            g.draws = attempt + 1, g.repairs = round, g.fit = t.fit, g.tried = t.tried;
            return g;
        }
    }
    // no draw passed: the classic proportions, with the weights and the dress the seed's first draw leans toward
    FeatureRng rng = FeatureRng(seed, salt("generated architecture")).fork(0);
    Draws u;
    for (double& v : u) v = rng.uniform();
    const Rec drawn = build(u, 1);
    Rec r;
    r.weight = drawn.weight, r.dress = drawn.dress, r.parts = drawn.parts;
    r.weight.front = {1, 0};
    r.name = trial_name;
    ArchitectureTrial t;
    trial(r, t);
    r.name = name;
    r.note = note_of(r);
    g.record = r;
    g.draws = kTries, g.repairs = 4, g.fit = t.fit, g.tried = t.tried, g.sound = false;
    return g;
}

const GeneratedArchitecture& generated_architecture_info(uint64_t seed) {
    static std::mutex lock;
    static std::map<uint64_t, std::unique_ptr<GeneratedArchitecture>> known;
    {
        const std::lock_guard<std::mutex> hold(lock);
        const auto it = known.find(seed);
        if (it != known.end()) return *it->second;
    }
    auto made = std::make_unique<GeneratedArchitecture>(generate_architecture(seed));
    const std::lock_guard<std::mutex> hold(lock);
    std::unique_ptr<GeneratedArchitecture>& slot = known[seed];
    if (!slot) slot = std::move(made);
    return *slot;
}

const ArchitectureRecord& generated_architecture(uint64_t seed) { return generated_architecture_info(seed).record; }

const char* architecture_sample_text() {
    return R"SG(# Two architectures of one's own, to start from.
#
# `tilegen architecture --archetypes FILE` draws a street, a hall, a town wall
# and a module, and a piece of the town, in each architecture of a file;
# `tilegen architecture --check FILE` reads it and tries each on two hundred
# houses and on the sample scenes; `tilegen bake --scene town --archetypes
# FILE --architecture "long low barns"` bakes the town in one. The same lines
# in a map (`define architecture ... end`, then `architecture NAME`) bring
# their own. `tilegen architecture --print` writes the built-in ones with a
# note on every line, and `tilegen architecture --print NAME` any one whole.

# A record says what it changes of the classic architecture ...
define architecture long low barns
note long low houses of boards and timber under shallow gables of shakes whose eaves reach out; wide doors, no towers
house pitch 0.7 eaves 0.25
house upper 1.5
house door 1.125 1.625
house bay 1.25
upper window 0.55 0.5
main garden 0 least 3 most 5.5 two 4.5
porch width 1.625
turret often 0
dress shutters 0.2 boxes 0.1
weight storeys one 0.9 two 0.1
weight plan block 0.7 ell 0.3
weight shape gable 0.9 hip 0.1
weight roof shakes 1
weight wall timber 0.3 boards 0.7
weight adds none 0.4 one 0.4 two 0.2
end

# ... or of another, which `like` names first.
define architecture pointed brick
note the slate spires in brick: a little less steep, with fewer towers and more gables to the street
like slate spires
house pitch 1.4
weight plan block 0.3 ell 0.3 tee 0.2 tower 0.2
weight shape gable 0.4 hip 0.1 facing 0.5
weight wall brick 0.9 stone 0.1
weight brick-head soldiers 0.2 arch 0.8
end
)SG";
}

}  // namespace spritegen::tiles
