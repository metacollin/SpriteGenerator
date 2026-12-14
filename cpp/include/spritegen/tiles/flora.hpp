// Tile generator: plants as records.
//
// A plant of the detail layer is not a drawing function. It is a record in
// text: a skeleton that bears parts. The code keeps a kit of well-drawn parts
// (stems and arms painted as tapering strokes of bark, masses of leaf clumps,
// tiers of boughs, fruit); a record says which of them a species has, how
// many, where, and in what proportions. A record is written by hand, or drawn
// from a seed (generate_plant).
//
// An individual is grown from the record and a seed, then drawn. Its sizes
// are in tiles (a tile is a metre across), so a record means the same on
// tiles of 16, 24 and 32 pixels. The skeleton is grown in three dimensions
// (across, depth, height) and shown through the view: top-down in the view of
// what stands, where depth counts half and heights in full; from the side,
// where depth does not show.
//
//   define plant parasol
//   note a tall bowed stem; a wheel of rising arms carries one broad crown, flat below
//   habit tree
//   height 1.15 1.6
//   stem girth 0.13 taper 0.35
//   course bow 0.1
//   arms top 6 8 long 0.5 rise 32
//   bears mass at top wide 1.5 tall 0.44 flat below 0.1 of leaf
//   bark plain of bark
//   on grass forest
//   thick forest
//   plenty 110
//   end
//
// Every line is explained in the note that stands before the built-in
// species (flora_text()), and in the README ("Plants as records").
//
// A biome grows species: `grows NAME [SHARE]` in its record (see
// archetypes.hpp). A biome that says none grows the four known kinds: tree,
// pine, bare tree and bush, which are records like the others.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "spritegen/image.hpp"
#include "spritegen/tiles/details.hpp"
#include "spritegen/tiles/materials.hpp"

namespace spritegen::tiles {

struct Records;

enum class PlantHabit : uint8_t { tree, shrub };
// How a stem runs from its foot to its top.
enum class StemCourse : uint8_t { straight, lean, bow, wavy, zigzag, spiral, arch };
constexpr int kStemCourses = 7;
// How it branches.
enum class Arms : uint8_t { none, top, whorls, alternate, fork, wild };
constexpr int kArmWays = 6;
// How an arm leaves the stem.
enum class Attitude : uint8_t { rise, level, droop, square };
enum class PlantPartKind : uint8_t { mass, tiers };
constexpr int kPlantPartKinds = 2;
enum class PlantPartWhere : uint8_t { top, tips, along_arms, around_stem };
enum class TierProfile : uint8_t { cone, column, lens, funnel, hourglass };
constexpr int kTierProfiles = 5;
// To which side a hollow mass is open.
enum class MassOpen : uint8_t { below, above, left, right };
constexpr int kMassOpens = 4;
// The colours of a part: a family of ramps, which the biome paints.
enum class PlantRole : uint8_t { leaf, needle, bark, pine_bark, pale_bark, fruit, white, yellow, pink, violet, red };
constexpr int kPlantRoles = 11;

const char* course_name(StemCourse c);
const char* arms_name(Arms a);
const char* attitude_name(Attitude a);
const char* where_name(PlantPartWhere w);
const char* profile_name(TierProfile p);
const char* open_name(MassOpen o);
const char* role_name(PlantRole r);

// What a skeleton bears: one `bears` line of a record.
struct PlantPart {
    PlantPartKind kind = PlantPartKind::mass;
    PlantPartWhere where = PlantPartWhere::top;
    // A mass along arms: how many to an arm; around stem: how many up the stem. Tiers: how many to a stack (from
    // `count` to `count_hi`, more on the larger individuals); along arms: how many along each arm.
    int count = 1, count_hi = 1;
    double from = 0.4;  // around stem: from this share of the stem's height on
    // A mass: how wide, how tall and how deep its body of leaves is, in tiles (deep 0: as deep as wide). Tiers: how
    // wide the widest is; and how tall a stack stands over a top or a tip, or one tier on an arm is (0: by its
    // width).
    double wide = 1.0, tall = 0.6, deep = 0;
    // A mass: its outline, the exponent of a superellipse: below 1 a star of four points, 1 a diamond, 2 round, 4
    // and more a square with round corners.
    double shape = 2;
    // ... cut flat so far below its middle, and above it, in shares of half its height (1: not cut)
    double flat_below = 1, flat_above = 1;
    // Hollow: the share of its middle that is open (0: none). A hollow mass is a closed ring (`gap` 0), or open to
    // one side over `gap` of its round: a horseshoe, a crescent. Open below, the stem comes in through the gap
    // and carries it from inside.
    double hollow = 0;
    MassOpen open = MassOpen::below;
    double gap = 0;
    double shrink = 1;  // of several up a stem or out an arm, each so many times the size of the one before
    TierProfile profile = TierProfile::cone;  // tiers: how their widths run over the height
    double spaced = 0;                // tiers: the share of each step that is bare stem between two of them
    bool plates = false;              // tiers: flat plates of leaf, not boughs that end in points
    PlantRole role = PlantRole::leaf;
    bool operator==(const PlantPart&) const = default;
};

// A species.
struct PlantRecord {
    std::string name, note;
    PlantHabit habit = PlantHabit::tree;
    // The height of a stem, from foot to top, in tiles: the individuals of a set spread over the range, and all
    // their other sizes go with it (the sizes of a record are those of an individual in the middle of the range).
    double height_lo = 1.2, height_hi = 1.2;
    // Stems from one foot, which lean apart: their tops stand `spread` from the middle.
    int stems_lo = 1, stems_hi = 1;
    double spread = 0;
    // A stem: its girth at the foot (its width, in tiles), how much of it the stem has lost at its top, a swelling
    // (where up the stem, and how much wider there), and joints (rings across it at even steps).
    double girth = 0.14, taper = 0.3;
    double swell_at = 0, swell_by = 0;
    int joints = 0;
    // The course, and how far it carries the stem aside, in shares of its height (an arch: how far away it comes
    // back to the ground, in tiles); the bends of a wavy or zigzag stem, the turns of a spiral.
    StemCourse course = StemCourse::straight;
    double course_by = 0;
    int course_n = 0;
    // The arms: how many (a wheel from the top, or to a whorl, or alternately up the stem; levels of a fork), how
    // many whorls, how long (in tiles), from which share of the stem's height on, how each next one up the stem (or
    // each level of a fork) is so many times as long, the angle of a fork (degrees to each side); the reach of wild
    // arms to each side (`arm_wide`).
    Arms arms = Arms::none;
    int arms_lo = 0, arms_hi = 0;
    int whorls_lo = 0, whorls_hi = 0;
    double arm_long = 0, arm_from = 0.4, arm_shrink = 1, arm_angle = 0, arm_wide = 0;
    // ... and how they leave the stem: rising (by so many degrees; below 0 they run down), level, drooping (they
    // rise to a crest, `crest` of their length high, and their tips hang so many of their lengths below where they
    // start), or square (out level, then straight up so many tiles).
    Attitude attitude = Attitude::level;
    double attitude_by = 0;
    double crest = 0.4;
    // Its order: 1 strict (whorls at even steps, arms at even angles, forks by one angle, all of one length), down
    // to 0 wild: steps, angles and lengths are all moved by the individual's seed, the more the lower: from crystal
    // order to a tangle.
    double order = 1;
    std::vector<PlantPart> bears;  // at most three
    // Fruit: how many, on how many of eight individuals, and their colour. In its masses; on its tiers if it has
    // no masses; at the ends of its limbs if it bears nothing else.
    int fruit = 0, fruit_on = 0;
    PlantRole fruit_role = PlantRole::fruit;
    // Its bark: with streaks along the limbs, or plain; and its colour.
    bool bark_streaks = true;
    PlantRole bark = PlantRole::bark;
    // Where it stands, top-down: the grounds its foot may stand on, and those on which it stands thick (lists of
    // names separated by spaces); how many of the candidates on its ground become one of it where its drift is
    // full, of a thousand, top-down and in the side view; and the value of its field of drifts below which there is
    // none of it, of 1024.
    std::string on = "grass forest", thick = "forest";
    int plenty_top = 100, plenty_side = 140;
    int drifts_top = 800, drifts_side = 680;
    bool operator==(const PlantRecord&) const = default;
};

// The text of a record, as the reader of archetypes.hpp reads it back: the same record.
std::string write_record(const PlantRecord& r);

// The built-in species as text, with a note that explains every line; and read.
const char* flora_text();
const std::vector<PlantRecord>& builtin_plants();
// A sample of species of one's own, and a biome that grows them (docs/tiles/flora_sample.txt).
const char* flora_sample_text();

// The species of a name: one's own, a built-in one, or generated-N, that of the seed N. Null if there is none.
const PlantRecord* find_plant_record(std::string_view name, const Records* own = nullptr);

// The four known kinds, which a biome grows that names no species: tree, pine, bare tree, bush.
const std::vector<std::string>& known_plants();

// What a record is checked for when it ends: empty if it can be drawn, or why it is refused. Nothing is refused
// for how it looks: any part may sit at any place on any skeleton. What is refused is what cannot be drawn: a plant
// larger than the largest there may be (kPlantTall, kPlantWide), or one with more parts than a picture holds
// (kPlantParts).
std::string plant_fault(const PlantRecord& r);
// ... and what its individuals are checked for as they are drawn, in a set of the seed `seed`, on tiles of 16, 24
// and 32 pixels and in both views: empty if every one is a picture that is not empty, one piece that stands on its
// foot, inside the largest size, with no limb lost; or what fails first. (The generator draws a species again only
// if this fails with the seed 0; a record of one's own is not refused for it.)
std::string plant_drawn_fault(const PlantRecord& r, uint64_t seed);
// ... and a measure of how much of its structure shows on the smallest tiles, which refuses nothing (the tool
// prints it): empty if, on tiles of 16 pixels top-down, every individual shows something of its skeleton (a shrub
// every one of its stems: two pixels of bark at least), one of its arms at least if each bears something of its
// own, as many of its masses as on tiles of 32 pixels within one and half of them at least (five pixels of each),
// and its tiers but one at most (three pixels of each); or what does not show first.
std::string plant_shows_fault(const PlantRecord& r, uint64_t seed);
// What a record is, in words: its stems, its arms, what it bears (the note of a generated species).
std::string plant_note(const PlantRecord& r);

// ------------------------------------------------------------ from a seed --

// A species drawn from all that the model can draw: a habit, a course, a way of branching, an order, and up to
// three parts of any kind at any place, each setting over its full range, the extremes included; with a note in
// words. There is no table of what suits what, and nothing is drawn again for how it looks. Its size is a setting
// of its own (the larger of the width and the height of its largest individual, from a third of a tile to nearly
// four tiles): its proportions are drawn first, then all its lengths are set to that size by one factor. Only
// what is broken is drawn again from a fork of the seed: an empty picture, a plant in pieces or off its foot, a
// lost limb, a record that does not fit the largest size.
struct GeneratedPlant {
    PlantRecord record;
    int draws = 1;       // draws made (1: the first one was kept)
    double fitted = 1;   // the factor by which its lengths were set to its size
    std::string why;     // why the draws before the one kept were not kept (the last of them)
};
GeneratedPlant generate_plant(uint64_t seed);
// ... kept: the species `generated-N`.
const PlantRecord& generated_plant(uint64_t seed);
const GeneratedPlant& generated_plant_info(uint64_t seed);

// ------------------------------------------------------------ individuals --

constexpr int kIndividuals = 8;       // of a species, in a set
// The largest plant there may be: its picture so tall and so wide, in tiles; and with so many parts (masses and
// tiers together) on one individual. The detail layer itself has no limit; these keep a set and its scattering
// small and quick.
constexpr double kPlantTall = 4.0;
constexpr double kPlantWide = 4.0;
constexpr int kPlantParts = 400;

// One individual of a species, drawn.
struct PlantPicture {
    Image image;               // as a Detail holds it: with its shadow, one clear pixel around what is drawn
    int foot_x = 0, foot_y = 0;
    int radius = 0;            // the room its foot takes, in pixels
    // What was grown and drawn, for those who check it:
    int limbs = 0;             // limbs of its skeleton (stems, arms, the arms of arms)
    int limbs_drawn = 0;       // ... of which so many have pixels of their own
    int thinnest = 0;          // the thinnest limb, in pixels across
    int masses = 0, tiers = 0; // masses of leaf and tiers it bears (the masses along one drooping arm are one: a strand)
    int masses_drawn = 0, tiers_drawn = 0;  // ... of which so many show
    // What shows of it in the end: its stems, and those of which two pixels of bark show; the masses of which five
    // pixels show, the tiers of which three do (on tiles of 16; as much of each on larger ones); its pixels of bark
    // and of leaf.
    int stems = 0, stems_clear = 0, masses_clear = 0, tiers_clear = 0;
    int arms = 0, arms_clear = 0;  // the arms that leave its stems, and those of which two pixels of bark show
    int bark = 0, leaf = 0, fruit = 0;  // ... and fruit drawn
    int pieces = 0;            // pieces its ink falls into (1: it holds together)
    bool foot_inked = false;   // it stands: its roots (or the leaves it stands on) are drawn, on its lowest rows
    int lowest = 0;            // the lowest row of its ink (of the picture)
    double wide = 0, tall = 0; // what is drawn of it, in tiles (without its shadow)
    double shadow_reach = 0;   // how far its shadow reaches beyond its ink to the east, in tiles
    double height = 0;         // of its tallest point over the ground, in tiles (as grown)
};
// `individual`: 0 to kIndividuals - 1; `dress`: kOnBare, kOnGrass or kOnSnow.
PlantPicture draw_plant(const PlantRecord& r, const Tint& tint, uint64_t seed, int individual, View view, int tile, uint8_t dress);

// The species a biome grows, with their shares: those its record names, or the four known kinds.
struct FloraEntry {
    PlantRecord plant;
    double share = 1;
};
std::vector<FloraEntry> flora_of(const Tint& tint);

}  // namespace spritegen::tiles
