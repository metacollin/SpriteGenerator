// Tile generator: solids in the one projection (private; shared by the
// buildings and the objects).
//
// Everything that stands is seen in one projection (see buildings.hpp): a
// point z pixels above the ground at a depth gy (down the screen, toward the
// viewer, who looks from the south and from above) is drawn z rows above gy.
// So a level circle stays a circle, a band round an upright cylinder is the
// front half of a circle, and a wall that faces east or west is not seen.
//
// A solid is drawn by casting a ray through every pixel: the points (x, y, z)
// whose x and y - z are those of the pixel. What the pixel shows is the first
// point of the solid that the ray meets, coming from the viewer. Each pixel
// keeps the depth of what it shows, gy + z (larger is nearer), and a later
// solid replaces it only where it is nearer: parts may be drawn in any order,
// and the nearer one stays.
//
// A skin says what ink each point of a surface takes. It is told where the
// point lies on its face (around and along a round one, across and up a flat
// one) and the tone of the angle between the face and the light, in bands; so
// courses of brick, the bands of a stack, staves and hoops, rows of rivets,
// seams and corrugation follow the surface as it curves.
//
// The light is that of the lines (lines_internal.hpp): it comes from the
// north-west and from above, and what stands z pixels up casts its shadow
// 0.4 z to the east and 0.2 z to the south. The shadow of a solid on the
// ground is worked out from that light, ray by ray, in two steps (a core, and
// a fringe of a pixel along its far side); where one solid stands between the
// light and another, the other is shaded too.
#pragma once

#include <cstdint>
#include <functional>
#include <limits>
#include <vector>

#include "buildings_internal.hpp"

namespace spritegen::tiles::building_detail {

// A point or a direction: x to the east, y to the south (down the screen,
// toward the viewer), z up; in pixels.
struct V3 {
    double x = 0, y = 0, z = 0;
};

// What stands z pixels up casts its shadow so far to the east and to the
// south, times z (the rule of the lines and the poles).
constexpr double kShadowEast = 0.4, kShadowSouth = 0.2;

enum class Face : uint8_t {
    top,     // what looks up: the top of a box, of a cylinder or a solid of revolution; a disc
    south,   // the south face of a box; the south end of a cylinder that lies north-south
    side,    // the round side of a cylinder or a solid of revolution; the slopes of a pyramid
    inside,  // the inside of the far wall of a hollow cylinder, seen through its mouth
};

// A point of a surface, as a skin is told of it.
struct Surf {
    V3 p;  // where it is
    V3 n;  // the outward normal, of length 1
    Face face = Face::top;
    // Where it lies on its face, in pixels:
    //   the top of a box: u east of its west edge, v south of its north edge;
    //   the south face of a box: u east of its west edge, v up from its foot;
    //   the top of an upright cylinder or a disc: u east, v south of the axis;
    //   a round side: u the arc from the front round to the east (to the
    //     west below 0), v up from the foot;
    //   a cylinder lying east-west: u east of its west end, v the arc from its
    //     top down its south side; one lying north-south: u the arc from its
    //     top down its east side (its west side below 0), v north of its south
    //     end; its south end: u east, v up from the axis;
    //   the inside of a hollow: u the arc from the back round to the east, v
    //     down from the rim;
    //   a slope of a pyramid: u east of its middle, v up from its foot;
    //   a rod: u the arc round it from the side that faces up most, v along
    //     it from its first end; its ends: u and v across the end (face
    //     south).
    double u = 0, v = 0;
    int band = 5;  // the tone of the angle to the light, in bands: 2 (turned away) to 7 (toward it)
    int slope = 0;  // which slope of a pyramid: 0 south, 1 east, 2 west, 3 north
};

// The ink a skin gives a point. A ramp of kAir: nothing shows there.
struct Paint {
    uint8_t ramp = kAir;
    int tone = 5;
};
using Skin = std::function<Paint(const Surf&)>;
// The radius of an upright solid of revolution at a height above its foot
// (0 to its height). A ray finds its surface by steps of a quarter of a
// pixel, then halves the last step: a part thinner than a step may be missed.
using Profile = std::function<double(double)>;

// The tone of the angle between a surface (its outward normal) and the light,
// in bands: 7 for what faces up, 6 for what faces the west, 4 for a wall that
// faces the south, 3 for one that faces the east, 2 for what is turned away
// below.
int light_band(const V3& n);
// How near a normal comes to reflecting the light toward the viewer, in its
// direction across the ground (1: the line of a highlight on a round side of
// metal; 0 for what faces straight up).
double sheen(const V3& n);

class Solids {
public:
    explicit Solids(Pic& p);

    // The shapes. Each draws itself where it is nearer than what is drawn
    // already, and is kept for the shadows; each returns its number. Lengths
    // are in pixels; the z of a foot is how high it stands.
    //
    // A box from corner lo to corner hi: its top and its south face show.
    int box(V3 lo, V3 hi, const Skin& skin);
    // An upright cylinder on its foot (the middle of its base). With a hole of
    // radius `hole` down its middle (a flue): its top is a ring, and through
    // the hole the inside of its far wall shows; the hole goes on down to the
    // floor, as the flue of a stack goes on below its crown.
    int cylinder(V3 foot, double r, double h, const Skin& skin, double hole = 0);
    // A cylinder that lies from the middle of one end to the middle of the
    // other: along x (a and b at one y and z) or along y (at one x and z).
    int lying(V3 a, V3 b, double r, const Skin& skin);
    // A round bar from the middle of one end to the middle of the other, in
    // any direction: a brace, a rung, a rod of an engine. Its round side is
    // Face::side, its ends Face::south.
    int rod(V3 a, V3 b, double r, const Skin& skin);
    // An upright solid of revolution on its foot: a cone, a dome, a barrel.
    int revolve(V3 foot, double h, const Profile& radius, const Skin& skin);
    // A cone on its foot, of radius r there, its tip h above it.
    int cone(V3 foot, double r, double h, const Skin& skin);
    // A dome cap on its foot: the cap of a sphere, r round at its foot and h high.
    int dome(V3 foot, double r, double h, const Skin& skin);
    // A pyramid on its foot: half its width (east-west) and depth
    // (north-south), and its height.
    int pyramid(V3 foot, double half_w, double half_d, double h, const Skin& skin);
    // A level disc round its middle, or a ring with a hole.
    int disc(V3 centre, double r, const Skin& skin, double hole = 0);
    // A box from corner lo to corner hi whose top slopes: it rises from hi.z
    // along its south edge to `back` along its north edge (the desk of a
    // console). Its top (Face::top, its normal leaning toward the south) and
    // its south face show; u and v as on a box.
    int wedge(V3 lo, V3 hi, double back, const Skin& skin);
    // Where a shape is open, for the light and the shadows: a spoked wheel is
    // a disc to the rays of the pixels (its skin leaves the gaps out), and
    // here it lets the light through between its spokes. `where` is asked of
    // the point half way along a ray's way through the shape.
    void open(int shape, std::function<bool(const V3&)> where);
    // The ground the shapes drawn from now on stand on: the plane
    // z = z0 + slope * (y - y0); a roof that falls to the south has a slope
    // below 0. They are cut off below it. Level ground (z = 0) at first.
    void floor(double y0, double z0, double slope);

    int count() const { return static_cast<int>(shapes_.size()); }
    // The picture it draws on.
    Pic& pic() { return p_; }
    // What a pixel shows: its depth (gy + z; lowest() where no shape is) and
    // the number of its shape (-1 where none is).
    double depth(int x, int y) const;
    int owner(int x, int y) const;
    static double lowest() { return -std::numeric_limits<double>::infinity(); }
    // The point that a pixel of a shape shows.
    V3 point(int x, int y) const;

    // Is the point in the light: does no shape (but `except`) stand between
    // it and the light?
    bool lit(const V3& q, int except = -1) const;
    // Shades the pixels of the shapes [first, last) that another shape keeps
    // from the light: two tones darker, and one along the far side of that
    // shade.
    void shade(int first, int last);
    // Outlines the shapes [first, last) against the air: their pixels next to
    // a pixel where nothing solid is drawn grow darker, most on the side away
    // from the light.
    void outline(int first, int last);
    // The shadow of the shapes [first, last) on level ground (z = 0), in two
    // steps: a core (ink `core`) and a fringe of a pixel along its far side
    // (ink `fringe`), on the pixels where nothing solid is drawn.
    void shadow(int first, int last, uint8_t core, uint8_t fringe);

private:
    struct Shape {
        enum Type : uint8_t { box, cylinder, lying_x, lying_y, revolve, pyramid, disc, rod, wedge } type = box;
        V3 a, b;               // box, wedge: lo, hi; cylinder, revolve, pyramid: the foot; lying, rod: its ends; disc: its middle
        double r = 0, h = 0;   // radius (pyramid: half width), height (pyramid: half depth in b.x; rod: its length; wedge: its back)
        V3 axis, across;       // a rod: the way from a to b, and the way round it that u starts from (both of length 1)
        double hole = 0;
        Profile profile;
        double floor_y0 = 0, floor_z0 = 0, floor_slope = 0;
        V3 lo, hi;             // a box round it
        std::function<bool(const V3&)> open;  // where it lets the light through (see open())
    };
    // The ray o + t d inside the shape: [t0, t1], and the face it enters by
    // from above (the side of growing t). False if it misses.
    struct Span;
    bool span(const Shape& s, const V3& o, const V3& d, Span& out) const;
    int add(Shape s, const Skin& skin);
    void draw(int id, const Skin& skin);

    Pic& p_;
    std::vector<double> depth_;
    std::vector<int> owner_;
    std::vector<uint8_t> facing_;  // 1 where what is drawn faces the light
    std::vector<Shape> shapes_;
    double floor_y0_ = 0, floor_z0_ = 0, floor_slope_ = 0;
};

// ============================================================ the stack ==
//
// The stack of a hall (buildings_works.cpp): a round chimney of brick banded
// with stone, on the ridge of a roof that falls to the south. Its bands and
// courses are level circles round it, so on the screen each is the front
// half of a circle, as the edge of its crown is; its foot is where it meets
// the slope of the roof; its crown is seen from above, whole.
struct StackPlan {
    double x = 0, gy = 0;               // its axis: across, and its depth on the ground
    int r = 9, crown = 11, flue = 7;    // the radii of its shaft, its crown, its flue
    int crown_h = 3;                    // the height of the crown's round side
    double top = 0;                     // the height of its top
    // the roof's south slope, which it stands on: z = roof_z0 + roof_slope * (y - roof_y0)
    double roof_y0 = 0, roof_z0 = 0, roof_slope = 0;
    // The middle of its top on the screen (where its smoke rises).
    double mouth_x() const { return x; }
    double mouth_y() const { return gy - top; }
};
// The stack of a hall H pixels high with a front Hf high, whose ridge ends
// on row `ridge` of the screen, its axis at column x.
StackPlan hall_stack(const Scale& S, int H, int Hf, int ridge, int x);
// Draws a stack, and its shade on the roof, which lies on the rows
// [roof_from, roof_to) of the picture.
void draw_stack(const Scale& S, Pic& p, const StackPlan& st, uint64_t seed, bool snowy, int roof_from, int roof_to);

}  // namespace spritegen::tiles::building_detail
