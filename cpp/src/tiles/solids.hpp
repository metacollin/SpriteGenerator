// Tile generator: solids in a projection (private; shared by the buildings
// and the objects).
//
// Everything that stands is seen from the south and from above, in a
// projection (see Projection below): a point z pixels above the ground at a
// depth gy (down the screen, toward the viewer) is drawn b z rows above where
// the ground at gy shows, and the ground at gy shows a (gy - yf) rows below
// or above the front edge yf of its rectangle. What stands (houses, objects,
// lines and poles, trees and the things of the detail layer) is seen with
// its tops at a half (standing_view: a = 0.5, b = 1):
// a level circle is an ellipse twice as wide as it is deep, a band round an
// upright cylinder the front half of such an ellipse, the top of a box shows
// half as deep as it is, and walls stand as tall as they are. The halls,
// ramparts and modules are still seen as everything was at first, with the
// ground in full (hall_view: a = b = 1), until they are built anew. In every
// view a wall that faces east or west is not seen.
//
// A solid is drawn by casting a ray through every pixel: the points (x, y, z)
// whose column and row are those of the pixel. What the pixel shows is the
// first point of the solid that the ray meets, coming from the viewer. Each
// pixel keeps the depth of what it shows (b gy + a z: larger is nearer), and
// a later solid replaces it only where it is nearer: parts may be drawn in
// any order, and the nearer one stays.
//
// A skin says what ink each point of a surface takes. It is told where the
// point lies on its face (around and along a round one, across and up a flat
// one), the pixel it is drawn on, and the tone of the angle between the face
// and the light, in bands; so courses of brick, the bands of a stack, staves
// and hoops, rows of rivets, seams and corrugation follow the surface as it
// curves.
//
// The light is that of the lines (lines_internal.hpp): it comes from the
// north-west and from above, and what stands so many rows up on the screen
// casts its shadow 0.4 of them to the east and 0.2 of them to the south, on
// the screen, in every view. The shadow of a solid on the ground is worked
// out from that light, ray by ray, in two steps (a core, and a fringe of a
// pixel along its far side); where one solid stands between the light and
// another, the other is shaded too. The tones of the faces are set in every
// view as everything that stands was designed: by the angle to the light of
// the tones (see tone_light), so that a wall facing the south is a tone
// lighter than one facing the east.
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

// The way to the light of the tones, of length 1: the light of the first
// view, where depth on the ground counted in full, from the west-north-west
// and above. It sets the bands of the faces of what stands in every view (a
// wall that faces the south takes band 4, one that faces the east band 3,
// what faces the west 6, what faces up 7) and where metal catches its
// highlight, as everything was designed. The shadows and the shade are cast
// by the light of the view (Projection::to_light), which keeps them where the
// poles cast theirs on the screen: on the ground of the view of what stands
// it comes from the north-west, from where a wall that faces the south would
// be as dark as one that faces the east.
V3 tone_light();

// ====================================================== the projection ==
//
// How a point is seen, said in one place. A point (x, y, z) shows at column
// x and row yf + a (y - yf) - b z: depth on the ground counts a, a height
// counts b, and the view is anchored at the row yf, the front edge of the
// rectangle the picture stands on (where the ground's y is the row), so that
// a footprint shrinks toward its front. Its depth along the ray of its pixel
// is b y + a z (larger: nearer the viewer), and that ray runs along (0, b, a).
// The light stays where the lines and the poles have it on the screen: what
// rises so many rows casts its shadow 0.4 of them to the east and 0.2 of them
// to the south, on the screen (on the ground, 0.2 / a of them to the south).
//
// Everything that stands is seen with its tops at a half (standing_view:
// a = 0.5, b = 1, anchored at the front edge of its rectangle, so that a tile
// of its ground is a unit across and two deep, and a level circle shows as an
// ellipse twice as wide as it is deep), but for the halls, ramparts and
// modules, which are still seen with the ground in full (hall_view: a = b = 1,
// where the anchor does not matter). What turns a point, a height or a run on
// the ground into rows of the screen, or compares depths, goes through these,
// never by hand.
struct Projection {
    double a = 1, b = 1;  // what a run straight back on the ground, and a height, count for on the screen
    double yf = 0;        // the row of the front edge of the rectangle, where the view is anchored
    double row(const V3& p) const { return a * p.y + (1 - a) * yf - b * p.z; }
    double depth(const V3& p) const { return b * p.y + a * p.z; }
    // The way the ray of a pixel runs from the screen toward the viewer: along
    // it the column and the row stay, and the depth grows.
    V3 ray() const { return V3{0, b, a}; }
    // The point of column x at a row and a depth; the point of the ground
    // (z = 0) on a row.
    V3 point(double x, double r, double d) const {
        const double R = r - (1 - a) * yf, n = a * a + b * b;
        return V3{x, (a * R + b * d) / n, (a * d - b * R) / n};
    }
    V3 ground(double x, double r) const { return V3{x, (r - (1 - a) * yf) / a, 0}; }
    // The rows that a height rises, and that a run straight back on the
    // ground rises (the same wherever they stand); and the height, and the
    // run, that rise so many rows.
    double rows_up(double z) const { return b * z; }
    double rows_back(double run) const { return a * run; }
    double height_of_rows(double rows) const { return rows / b; }
    double run_of_rows(double rows) const { return rows / a; }
    // The way to the light: a step of it rises a unit.
    V3 to_light() const { return V3{-kShadowEast * b, -kShadowSouth * b / a, 1.0}; }
    // Where the light puts the shadow of a point on level ground (z = 0).
    V3 shadow(const V3& p) const {
        const V3 l = to_light();
        return V3{p.x - p.z * l.x, p.y - p.z * l.y, 0.0};
    }
};

// The view of what stands (houses, objects, lines, trees), anchored at the row
// yf of the front edge of its rectangle (a line: of its tile): its tops at a
// half.
constexpr double kStandingTops = 0.5;
inline Projection standing_view(double yf) { return Projection{kStandingTops, 1.0, yf}; }

// The light of the fronts, as the way to it (a step of it rises a unit). A
// front faces the south, away from the light of the view, which comes from
// the north-west behind what stands; it takes its tone in its band, as
// everything was designed (tone_light). What stands out of a front (a sill,
// a hood, a string course, the eaves, a wing before it) throws its shade on
// it by the light of the view mirrored in the plane of the front: from the
// south-west and above, as steep as the light comes down on the ground and
// leaning as far to the east. In the view of what stands a thing that stands
// out s throws its shadow on the front s / 0.4 = 2.5 s lower and s to the
// east; it shows s / 2 rows lower itself, so 2 s rows of its shadow show
// below it.
inline V3 front_light(const Projection& view) {
    const V3 l = view.to_light();
    return V3{l.x, -l.y, l.z};
}
// The view of the halls, the ramparts and the modules (and of the stack of a
// hall), until part 3 of the buildings pass builds them for the view of what
// stands: depth on the ground in full, as everything that stood was at first.
// (Lines and the things of the detail layer are drawn in it too, but only to
// compare: see LineLook::first_view in lines.hpp.)
inline Projection hall_view() { return Projection{1.0, 1.0, 0.0}; }

enum class Face : uint8_t {
    top,     // what looks up: the top of a box, of a cylinder or a solid of revolution; a disc
    south,   // the south face of a box; the south end of a cylinder that lies north-south
    side,    // the round side of a cylinder or a solid of revolution; the slopes of a pyramid
    inside,  // the inside of the far wall of a hollow cylinder, seen through its mouth
    roof,    // a slope of a roof (see Roof): u along its eaves, v the run up from them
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
    //     south);
    //   a face of a convex shape: as the plane that makes it says (see
    //     HalfSpace); a slope of a roof: u along its eaves (east on a slope
    //     that faces south or north, south on one that faces east or west),
    //     v the run up from its eaves, across the ground (see Roof).
    double u = 0, v = 0;
    int band = 5;  // the tone of the angle to the light of the tones, in bands: 2 (turned away) to 7 (toward it)
    int slope = 0;  // which slope of a pyramid or a roof: 0 south, 1 east, 2 west, 3 north
    int sx = 0, sy = 0;  // the pixel of the screen it is drawn on (column, row)
};

// A plane that bounds a convex shape: the points P with n . (P - at) <= 0
// lie inside (`at` a point of the plane: worked out so, a plane and its
// mirror image east and west give mirror images, to the last bit). What it
// tells a skin of the face it makes: what face that is (and which slope, for
// a roof), and where a point lies on it: u = (P - o) . du, v = (P - o) . dv.
struct HalfSpace {
    V3 n, at;
    Face face = Face::side;
    int slope = 0;
    V3 o, du{1, 0, 0}, dv{0, 0, 1};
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

// The tone of the angle between a surface (its outward normal) and the light
// of the tones, in bands: 7 for what faces up, 6 for what faces the west, 4
// for a wall that faces the south, 3 for one that faces the east, 2 for what
// is turned away below. (A Solids tells its skins this band, in every view.)
int light_band(const V3& n);
// The same, by a light given as the way to it, of length 1.
int light_band(const V3& n, const V3& light);
// How near a normal comes to reflecting the light toward the viewer, in its
// direction across the ground (1: the line of a highlight on a round side of
// metal; 0 for what faces straight up).
double sheen(const V3& n);

class Solids {
public:
    // On the picture, in a view: standing_view of the front edge of the
    // rectangle for a house or an object, hall_view for the stack of a hall.
    Solids(Pic& p, const Projection& view);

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
    // The points inside all the planes: a convex shape that lies within the
    // box lo, hi (the roofs of houses and the walls under them: see Roof).
    // Each face is what its plane tells the skin.
    int convex(const std::vector<HalfSpace>& planes, V3 lo, V3 hi, const Skin& skin);
    // Where a shape is open, for the light and the shadows: a spoked wheel is
    // a disc to the rays of the pixels (its skin leaves the gaps out), and
    // here it lets the light through between its spokes. `where` is asked of
    // the point half way along a ray's way through the shape (of a disc, the
    // point where the ray crosses it).
    void open(int shape, std::function<bool(const V3&)> where);
    // The ground the shapes drawn from now on stand on: the plane
    // z = z0 + slope * (y - y0); a roof that falls to the south has a slope
    // below 0. They are cut off below it. Level ground (z = 0) at first.
    void floor(double y0, double z0, double slope);

    int count() const { return static_cast<int>(shapes_.size()); }
    // The picture it draws on.
    Pic& pic() { return p_; }
    // The view it draws in.
    const Projection& view() const { return view_; }
    // What a pixel shows: its depth (view().depth of its point; lowest()
    // where no shape is), the number of its shape (-1 where none is) and the
    // face of it (-1 where none is; else a Face).
    double depth(int x, int y) const;
    int owner(int x, int y) const;
    int face(int x, int y) const;
    static double lowest() { return -std::numeric_limits<double>::infinity(); }
    // The point that a pixel of a shape shows.
    V3 point(int x, int y) const;

    // Is the point in the light: does no shape (but `except`) stand between
    // it and the light? (Or a light given as the way to it, a step of which
    // rises a unit.)
    bool lit(const V3& q, int except = -1) const;
    bool lit(const V3& q, int except, const V3& to_light) const;
    // Shades the pixels of the shapes [first, last) that face the light and
    // that another shape keeps from it: two tones darker, and one along the
    // far side of that shade. Only the pixels that `receives` takes (asked
    // with the number of their shape and their Face), if it is given.
    using Takes = std::function<bool(int shape, int face)>;
    void shade(int first, int last, const Takes& receives = nullptr);
    // The same by the light of the fronts (front_light), for the pixels that
    // face it: kFrontShade tones darker (the fronts, in their soft light, are
    // busy with courses and joints, so their shade is a tone deeper), and one
    // along its far side.
    static constexpr int kFrontShade = 3;
    void shade_front(int first, int last, const Takes& receives = nullptr);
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
        enum Type : uint8_t { box, cylinder, lying_x, lying_y, revolve, pyramid, disc, rod, wedge, convex } type = box;
        std::vector<HalfSpace> planes;  // a convex shape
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
    void shade_by(const V3& to_light, const std::vector<uint8_t>& facing, int first, int last, const Takes& receives, int deep);

    Pic& p_;
    Projection view_;
    V3 to_light_, light_;  // the way to the light that casts shadows and shade in its view: a step of it rises a unit; of length 1
    V3 to_front_, front_;  // ... to the light of the fronts
    std::vector<double> depth_;
    std::vector<int> owner_;
    std::vector<uint8_t> facing_, facing_front_;  // 1 where what is drawn faces the light, the light of the fronts
    std::vector<int8_t> face_;                     // the Face of what is drawn (-1: nothing)
    std::vector<Shape> shapes_;
    double floor_y0_ = 0, floor_z0_ = 0, floor_slope_ = 0;
};

// ============================================================== roofs ==
//
// The roofs of houses, each made of convex shapes that the depth plane sorts,
// so that where two roofs meet the nearer surface is drawn: a lower roof that
// runs into a higher one meets it in a valley, and the planes of one roof meet
// in its ridge and its hips, all from the geometry.
//
// A roof stands on walls from x0 to x1 and from y0 to y1, whose tops are at
// zw (a lean-to: the wall it leans on). Its outer surface rises `pitch` of its
// run from its eaves; the eaves reach `over` past the walls on every side and
// are `thick` deep, up and down: so much shows of the boards at their edge.
// Its underside meets the tops of the walls. Its slopes are Face::roof, told
// which way they face (slope: 0 south, 1 east, 2 west, 3 north) and where a
// point lies: u along the eaves (east on a slope that faces south or north,
// south on one that faces east or west, from the end of the eaves), v the run
// up from the eaves, across the ground (the same for all the slopes of one
// roof at one height, so that the courses of each run along its eaves and
// meet the next slope's in the hip or the valley). The ends that face the
// south (the boards of the eaves, the barge boards of a gable that faces the
// south) are Face::south, u east of the west end of the eaves, v up from the
// foot of the boards.
struct Roof {
    enum Kind : uint8_t {
        gable_x,  // the ridge runs east and west; its gables face east and west, and are not seen
        gable_y,  // the ridge runs north and south: its gable faces the south and is seen whole
        hip,      // four slopes (over a square, a pyramid)
        lean_e,   // one slope, against a wall on the west, falling to the east
        lean_w,   // ... against a wall on the east, falling to the west
        lean_s,   // ... against a wall on the north, falling to the south
    };
    Kind kind = gable_x;
    double x0 = 0, x1 = 0, y0 = 0, y1 = 0;  // the walls it stands on
    double zw = 0;                          // the top of the walls; a lean-to: where its underside meets the wall it leans on
    double pitch = 0.9;
    double over = 4, thick = 3;
    // The height of its outer surface over the line of its eaves, and of its ridge (a lean-to: its top, against the wall).
    double eaves() const { return zw + thick - pitch * over; }
    double ridge() const;
    // How high the top of its walls is at (x, y): under a gable that faces the south, the gable; under a lean-to, its slope.
    double wall_top(double x, double y) const;
};
// Adds the shapes of a roof (one for a gable that runs east and west and for a
// hip, two for a gable that faces the south, one slab for a lean-to); returns
// the number of the first, the others following.
int add_roof(Solids& so, const Roof& r, const Skin& skin);
// Adds the walls under a roof, standing on z0: a box whose top follows the
// roof's underside, so that the gable of a roof whose ridge runs north and
// south is a triangle of wall on its south face, and the south face under a
// lean-to slopes with it. Its south face is Face::south (u east of x0, v up
// from z0); its top is hidden under the roof.
int add_walls(Solids& so, const Roof& r, double z0, const Skin& skin);
// A cone over a round tower of radius r round (cx, cy), its walls' tops at zw:
// its eaves reach `over` past the walls, a ring of boards `thick` deep, then it
// rises `pitch` of its run to its point. Its slope is Face::side (u the arc
// from the front, v up from the foot of the ring).
int add_cone_roof(Solids& so, double cx, double cy, double r, double zw, double pitch, double over, double thick, const Skin& skin);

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
