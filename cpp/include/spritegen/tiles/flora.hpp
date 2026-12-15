// Tile generator: plants as records.
//
// A plant of the detail layer is not a drawing function. It is a record in
// text: a skeleton that bears parts. The code keeps a kit of well-drawn parts
// (stems and arms painted as tapering strokes, or built as solids with a
// cross-section; masses of leaf clumps, tiers of boughs, caps, shelves,
// plates, pods, tubes, bells, spikes, orbs of threads; feet, marks, fruit); a
// record says which of them a species has, how many, where, in what
// proportions and in what colours. A record is written by hand, or drawn from
// a seed (generate_plant).
//
// An individual is grown from the record and a seed, then drawn. Its sizes
// are in tiles (a tile is a metre across), so a record means the same on
// tiles of 16, 24 and 32 pixels. The skeleton is grown in three dimensions
// (across, depth, height) and shown through the view: top-down in the view of
// what stands, where depth counts half and heights in full; from the side,
// where depth does not show.
//
//   define plant lantern stalk
//   note a bowed stalk; glowing pods hang under a wheel of arms
//   height 1.6 2.2
//   stem girth 0.12 taper 0.4
//   course bow 0.12
//   arms top 6 long 0.5 droop 0.4
//   bears pod under 1 wide 0.16 tall 0.22 drop of glow
//   bark plain of pale bark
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
#include "spritegen/tiles/leanings.hpp"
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
// The kinds of part a skeleton bears. A kind is a name with its forms and the words of its line (flora.cpp:
// part_kind_name, part_forms, part_form_name, its form of `bears`), a measure of its size for the skeleton
// (flora_grow.cpp: part_tall, part_reach), the profile of its solid (flora_solids.cpp: SolidPainter::part) and its
// options in the generator (flora_generated.cpp: draw_part): to add one, add it here and in those four places; the
// places, the colours, the marks, `float` and the counts come with it.
enum class PlantPartKind : uint8_t { mass, tiers, cap, shelf, plate, pod, tube, bell, spike, orb };
constexpr int kPlantPartKinds = 10;
// Where a part sits: on the top of each stem, at the tips of the arms, along the arms, around (up) the stem, on the
// ground around the foot, hanging under the tips (and under what sits there).
enum class PlantPartWhere : uint8_t { top, tips, along_arms, around_stem, foot, under };
constexpr int kPlantPlaces = 6;
enum class TierProfile : uint8_t { cone, column, lens, funnel, hourglass };
constexpr int kTierProfiles = 5;
// To which side a hollow mass is open.
enum class MassOpen : uint8_t { below, above, left, right };
constexpr int kMassOpens = 4;
// The colours of a body, a part or a mark: a family of ramps, which the biome paints. Any role on anything.
enum class PlantRole : uint8_t { leaf, needle, bark, pine_bark, pale_bark, fruit, white, yellow, pink, violet, red, glow, crystal, flesh, moss };
constexpr int kPlantRoles = 15;

// The body of a stem (or of the arms): its cross-section.
//   round   painted as a stroke (or built as a solid where its top, its run or its marks ask for it)
//   square  a square, a corner toward the viewer
//   flat    a ribbon or a board, which may twist as it rises
//   ribbed  a star of ribs: a column cactus, a fluted pillar
//   hollow  a tube, open at its top: the dark inside and a light rim show
//   pads    a chain of flat pads, each grown from the edge of the one below, alone or forking (a stem only)
enum class Section : uint8_t { round, square, flat, ribbed, hollow, pads };
constexpr int kSections = 6;
// How the girth runs over the height, beyond its taper and its swelling: smooth; beads (a chain of balls or
// spindles); drums (a stack of drums, each so many times as wide as the one below); a waist (an hourglass); a club
// (thickest at the top).
enum class StemRun : uint8_t { smooth, beads, drums, waist, club };
constexpr int kStemRuns = 5;
// How a stem ends: a point (as a stroke ends), round, flat, open (a cup; a hollow stem is always open).
enum class StemTop : uint8_t { point, round, flat, open };
constexpr int kStemTops = 4;
// How a plant stands: on roots (plain), flared, on fins (buttresses), on stilts (thin roots that arch from a way up
// the stem to the ground around), on a bulb, on a mound; or not at all: it floats a gap over the ground.
enum class FootKind : uint8_t { plain, flared, fins, stilts, bulb, mound, floats };
constexpr int kFootKinds = 7;
// Marks on a body or a part, in a colour of their own. Where a pattern has a layout, an automaton decides it.
enum class MarkKind : uint8_t { none, streaks, rings, scales, spots, ribs, bands, thorns, veins };
constexpr int kMarkKinds = 9;

const char* course_name(StemCourse c);
const char* arms_name(Arms a);
const char* attitude_name(Attitude a);
const char* where_name(PlantPartWhere w);
const char* part_kind_name(PlantPartKind k);
const char* profile_name(TierProfile p);
const char* open_name(MassOpen o);
const char* role_name(PlantRole r);
const char* section_name(Section s);
const char* run_name(StemRun r);
const char* top_name(StemTop t);
const char* foot_name(FootKind f);
const char* mark_name(MarkKind m);
// The forms of a kind of part (a cap: dome, disc, bell, cone, funnel, umbrella; ...): how many, and their names
// (null beyond them). A kind without forms has one, "".
int part_forms(PlantPartKind k);
const char* part_form_name(PlantPartKind k, int form);

// A mark: its kind, how many (rings, bands, ribs, thorns, veins; how dense spots, scales and streaks are: 0 by
// its size), and its colour.
struct PlantMark {
    MarkKind kind = MarkKind::none;
    int count = 0;
    PlantRole role = PlantRole::bark;
    bool operator==(const PlantMark&) const = default;
};

// A cross-section, and what goes with it.
struct BodySection {
    Section kind = Section::round;
    int n = 0;          // ribbed: its ribs (3 to 16); pads: how many pads (levels of a fork)
    double k = 0;       // flat: how thin (its thickness, in shares of its width); ribbed: how deep its grooves; hollow:
                        // the share of its girth that is open; pads: how thick a pad is, in shares of its width
    double twist = 0;   // flat: turns over its length
    bool fork = false;  // pads: two from the edge of each
    bool inside_set = false;
    PlantRole inside = PlantRole::bark;  // hollow: the colour of its inside (if not said: its own, in the dark)
    bool operator==(const BodySection&) const = default;
};

// What a skeleton bears: one `bears` line of a record.
struct PlantPart {
    PlantPartKind kind = PlantPartKind::mass;
    PlantPartWhere where = PlantPartWhere::top;
    // How many at the place, from `count` to `count_hi` (more on the larger individuals): a mass along arms: to an arm;
    // around stem: up the stem. Tiers: to a stack (along arms: along each arm). The other kinds: so many in a
    // cluster at a top, a tip or under it; so many along each arm, up the stem, around the foot.
    int count = 1, count_hi = 1;
    double from = 0.4;  // around stem: from this share of the stem's height on
    // A mass: how wide, how tall and how deep its body of leaves is, in tiles (deep 0: as deep as wide). Tiers: how
    // wide the widest is; and how tall a stack stands over a top or a tip, or one tier on an arm is (0: by its
    // width). The other kinds: how wide and how tall (a spike: how long) one is, and how deep (0: as wide).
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
    // The other kinds: a form of the kind (see part_forms), a spike's faces (3 to 8; 0: four), an orb's threads (0:
    // by its size); whether it hangs from its place (a pod; what sits under the tips always hangs); how far it
    // floats from what carries it, in tiles; and a mark on it.
    int form = 0;
    int faces = 0;
    int rays = 0;
    bool hangs = false;
    double lift = 0;
    PlantMark mark;
    PlantRole role = PlantRole::leaf;
    bool operator==(const PlantPart&) const = default;
};

// A species.
struct PlantRecord {
    std::string name, note;
    PlantHabit habit = PlantHabit::tree;
    // The height of a stem, from foot to top, in tiles: the individuals of a set spread over the range, and all
    // their other sizes go with it (the sizes of a record are those of an individual in the middle of the range).
    // 0: it has no stem, and what it bears stands on the ground itself.
    double height_lo = 1.2, height_hi = 1.2;
    // Stems from one foot, which lean apart: their tops stand `spread` from the middle.
    int stems_lo = 1, stems_hi = 1;
    double spread = 0;
    // A stem: its girth at the foot (its width, in tiles), how much of it the stem has lost at its top, a swelling
    // (where up the stem, and how much wider there), and joints (rings across it at even steps); how the girth runs
    // beyond that (beads: how many, and whether they are spindles; drums: how many, and how many times as wide each
    // is as the one below; a waist: how narrow it is in the middle; a club: how many times as thick it is at its top).
    double girth = 0.14, taper = 0.3;
    double swell_at = 0, swell_by = 0;
    int joints = 0;
    StemRun run = StemRun::smooth;
    int run_n = 0;
    double run_by = 0;
    bool spindles = false;
    // Its body: the cross-section of the stem and how it ends; and the cross-section of its arms.
    BodySection section;
    StemTop top = StemTop::point;
    BodySection arm_section;
    // Its foot: how it stands; fins and stilts: how many (and how tall the fins are, from how far up the stilts
    // run); flared, a bulb, a mound: how wide; floats: how far over the ground, in tiles; and the colour of what the
    // foot adds (if not said: the body's).
    FootKind foot = FootKind::plain;
    int foot_n = 0;
    double foot_by = 0;
    bool foot_role_set = false;
    PlantRole foot_role = PlantRole::bark;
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
    std::vector<PlantPart> bears;  // at most kPlantLines
    // Fruit: how many, on how many of eight individuals, and their colour. In its masses; on its tiers if it has
    // no masses; at the ends of its limbs if it bears nothing else.
    int fruit = 0, fruit_on = 0;
    PlantRole fruit_role = PlantRole::fruit;
    // Its bark: the colour of its body (stems and arms; any colour), with streaks along the limbs or plain; and a
    // mark on its body.
    bool bark_streaks = true;
    PlantRole bark = PlantRole::bark;
    PlantMark mark;
    // Where it stands, top-down: the grounds its foot may stand on, and those on which it stands thick (lists of
    // names separated by spaces); how many of the candidates on its ground become one of it where its drift is
    // full, of a thousand, top-down and in the side view; and the value of its field of drifts below which there is
    // none of it, of 1024.
    std::string on = "grass forest", thick = "forest";
    int plenty_top = 100, plenty_side = 140;
    int drifts_top = 800, drifts_side = 680;
    bool operator==(const PlantRecord&) const = default;
};

// The most `bears` lines a record has. (The generator writes three at most; a record crossed from two others, line
// by line, may have more.)
constexpr int kPlantLines = 6;

// The text of a record, as the reader of archetypes.hpp reads it back: the same record. One setting (or one part)
// to a line, every line readable on its own.
std::string write_record(const PlantRecord& r);

// The built-in species as text, with a note that explains every line; and read.
const char* flora_text();
const std::vector<PlantRecord>& builtin_plants();
// A sample of species of one's own, and biomes that grow them (docs/tiles/flora_sample.txt).
const char* flora_sample_text();

// The species of a name: one's own, a built-in one, or generated-N, that of the seed N. Null if there is none.
const PlantRecord* find_plant_record(std::string_view name, const Records* own = nullptr);

// The four known kinds, which a biome grows that names no species: tree, pine, bare tree, bush.
const std::vector<std::string>& known_plants();

// What a record is checked for: empty if it can be drawn, or why not. Nothing is refused for how it looks: any part
// may sit at any place on any skeleton. What cannot be drawn is a plant larger than the largest there may be
// (kPlantTall, kPlantWide), or one with more parts than a picture holds (kPlantParts).
std::string plant_fault(const PlantRecord& r);
// What a record of one's own (or a mix of the lines of two records) is set to when it ends, as it is read: one
// larger than the largest there may be, or with more parts than a picture holds, is set to the largest, as the
// generator sets its own (the counts lowered first, the largest of them by one, again and again; then all its
// lengths by one factor, so that its proportions stay); one that fits is left as it is. Empty, or why it still
// cannot be drawn (not seen: then it is refused).
std::string plant_fit(PlantRecord& r);
// ... and what its individuals are checked for as they are drawn, in a set of the seed `seed`, on tiles of 16, 24
// and 32 pixels and in both views: empty if every one is a picture that is not empty, one piece that stands on its
// foot (what floats by design hangs together with what carries it by its gap), inside the largest size, with no
// limb lost; or what fails first. (A record of one's own is not refused for it; the generator draws a species again
// only if its picture is empty or too large: plant_broken.)
std::string plant_drawn_fault(const PlantRecord& r, uint64_t seed);
// ... what is technically broken alone, with the seed 0: a picture that is empty, or larger than the detail layer
// places (kPlantWide, kPlantTall). The one reason the generator draws again.
std::string plant_broken(const PlantRecord& r);
// ... and a measure of how much of its structure shows on the smallest tiles, which refuses nothing (the tool
// prints it): empty if, on tiles of 16 pixels top-down, every individual shows something of its skeleton (a shrub
// every one of its stems: two pixels of bark at least), one of its arms at least if each bears something of its
// own, as many of its masses as on tiles of 32 pixels within one and half of them at least (five pixels of each),
// and its tiers but one at most (three pixels of each); or what does not show first.
std::string plant_shows_fault(const PlantRecord& r, uint64_t seed);
// What a record is, in words: its stems, its body, its arms, what it bears (the note of a generated species).
std::string plant_note(const PlantRecord& r);

// ------------------------------------------------------------ from a seed --

// A species drawn from all that the model can draw: a habit, a body (a section, a run of its girth, a top, a foot,
// a mark), a course, a way of branching, an order, and up to three parts of any kind at any place, each in any
// colour, each setting over its full range, the extremes included; with a note in words. There is no table of
// what suits what, and nothing is drawn again for how it looks. Its size is a setting of its own (the larger of the
// width and the height of its largest individual, from a third of a tile to nearly four tiles): its proportions
// are drawn first, then all its lengths are set to that size by one factor. Only what is broken is drawn again,
// from a fork of the seed: an empty picture, a picture larger than the detail layer places.
//
// Leanings (leanings.hpp) steer it toward a theme: every option of every choice has a place on the axes it means
// something on (a cap or a pod is round, a spike or a square section angular; whorls and perfect forks are ordered,
// wild limbs wild; the glow role glows ...), and its weight is multiplied by exp(4 pull (closeness - 0.5)); a number
// that means something on an axis (a height on tall, a girth on heavy, a count of marks on ornate) is pushed toward
// the leaning by 0.8 pull of the way. No weight becomes 0, and both ends of every range stay reachable. With pull 0
// it draws what it draws without leanings, to the bit.
struct GeneratedPlant {
    PlantRecord record;
    int draws = 1;       // draws made (1: the first one was kept)
    double fitted = 1;   // the factor by which its lengths were set to its size
    std::string why;     // why the draws before the one kept were not kept (the last of them)
};
GeneratedPlant generate_plant(uint64_t seed, const Leanings& lean = Leanings{});
// ... kept, without leanings: the species `generated-N`.
const PlantRecord& generated_plant(uint64_t seed);
const GeneratedPlant& generated_plant_info(uint64_t seed);

// ------------------------------------------------------------ individuals --

constexpr int kIndividuals = 8;       // of a species, in a set
// The largest plant there may be: its picture so tall and so wide, in tiles; and with so many parts (masses, tiers
// and the other kinds together) on one individual. The detail layer itself has no limit; these keep a set and its
// scattering small and quick.
constexpr double kPlantTall = 4.0;
constexpr double kPlantWide = 4.0;
constexpr int kPlantParts = 400;

// One individual of a species, drawn.
struct PlantPicture {
    Image image;               // as a Detail holds it: with its shadow, one clear pixel around what is drawn
    int foot_x = 0, foot_y = 0;
    int radius = 0;            // the room its foot takes, in pixels
    // What was grown and drawn, for those who check it:
    int limbs = 0;             // limbs of its skeleton (stems, arms, the arms of arms, pads, stilts)
    int limbs_drawn = 0;       // ... of which so many have pixels of their own
    int thinnest = 0;          // the thinnest limb, in pixels across
    int masses = 0, tiers = 0; // masses of leaf and tiers it bears (the masses along one drooping arm are one: a strand)
    int masses_drawn = 0, tiers_drawn = 0;  // ... of which so many show
    int bodies = 0, bodies_drawn = 0;       // parts of the other kinds it bears, and of which so many show
    // What shows of it in the end: its stems, and those of which two pixels of bark show; the masses of which five
    // pixels show, the tiers of which three do (on tiles of 16; as much of each on larger ones); its pixels of bark
    // and of leaf.
    int stems = 0, stems_clear = 0, masses_clear = 0, tiers_clear = 0;
    int arms = 0, arms_clear = 0;  // the arms that leave its stems, and those of which two pixels of bark show
    int bark = 0, leaf = 0, fruit = 0;  // ... and fruit drawn
    // Whose its pixels are: its body (the stems), its arms, its foot (roots, fins, a bulb, a mound, stilts), each
    // `bears` line; and the pixels in the colour of a mark.
    int body_px = 0, arm_px = 0, foot_px = 0, mark_px = 0;
    std::vector<int> part_px;  // by `bears` line
    int pieces = 0;            // pieces its ink falls into (1: it holds together; what floats by design counts with what carries it)
    bool floats = false;       // something of it floats by design: the plant over the ground, or a part off its place
    bool foot_inked = false;   // it stands: its roots (or what stands on the ground of it) are drawn, on its lowest rows; or it floats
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
