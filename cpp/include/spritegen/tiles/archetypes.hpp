// Tile generator: biomes and archetypes as data.
//
// What a world looks like, and where a style leans, are records written as
// text. There are three kinds of record:
//
//   * A biome is what the world is: which of the two worlds whose colours
//     were chosen one by one it is painted over, what becomes of the colour
//     of every stuff (grass, water, stone ...), how much there is of each
//     kind of thing (its habits), and its sky.
//   * An archetype is a lean of style: where it turns the knobs of a style
//     (see style.hpp), all the way: a factor for a knob that scales, an
//     offset for the others.
//   * An axis is a pair of opposite archetypes. The style of a seed leans on
//     every built-in axis (see make_style).
//
// The nine biomes, ten archetypes and five axes that are built in are
// records too: builtin_text() is the file they are read from, compiled into
// the library, and `tilegen archetypes --print` writes it as it is. It
// begins with a note that explains every line a record may have.
//
// Records of one's own come from a file of the same form (`tilegen
// --archetypes FILE`) or from `define` blocks in a map (see read_map in
// sheets.hpp): the text is the same, so a record that the tool prints can be
// pasted into either. A record may not take the name of a built-in one (a
// copy of a built-in record, as `--print NAME` writes it, is that record and
// adds nothing). A name defined again with the same content is fine; with
// other content it is refused. Records are registered when they are drawn: a biome so gets a
// number for Tint::biome, and a style mixed by hand (`mix lush:0.6
// tidy:0.4`) a number for Tint::style. The same content always gets the same
// number, registering is safe from any thread, and nothing a caller holds is
// invalidated by it.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "spritegen/tiles/flora.hpp"
#include "spritegen/tiles/craft.hpp"
#include "spritegen/tiles/architecture.hpp"
#include "spritegen/tiles/materials.hpp"
#include "spritegen/tiles/style.hpp"

namespace spritegen::tiles {

// ----------------------------------------------------- stuffs and worlds --

// What a ramp is the colour of (see Stuff in materials_internal.hpp): grass,
// moss, water, white (foam, white petals, shells), earth, sand, stone, wood,
// straw, brick, bloom (flowers, toadstools), litter (fallen leaves), dye
// (wool, paint, glass), glow (lava, lights), gloom (the wall in the
// background, soot), leaf (trees, bushes, hedges), snow, ice, metal, rust
// (rust, copper, brass).
constexpr int kStuffs = 20;
const char* stuff_name(int stuff);  // null beyond them
int find_stuff(std::string_view name);  // -1 if there is none of that name
// The two worlds: 0 "temperate", 1 "pine coast".
const char* world_name(int world);
int find_world(std::string_view name);
// Where the middle of the hues of a stuff lies in a world, in degrees: the
// hue of the main ramp of the material that is most of that stuff (the
// lawn's for grass, the cobbles' for stone, the rugs' red for dye). What a
// stuff line of a biome says of hues turns around it (see StuffShift).
double stuff_hue(int world, int stuff);
// ... and in lightness (OKLab, 0 to 1) and chroma: the middle tone of the
// same ramp (fallen leaves: the middle of their three ramps). A biome that
// wants the middle of a stuff at lightness L says `light plus` L less this.
double stuff_light(int world, int stuff);
double stuff_chroma(int world, int stuff);

// --------------------------------------------------------------- records --

// What becomes of the colour of a stuff in a biome. Each colour of the
// stuff that its world has (a lightness L, a chroma C and a hue h, in
// OKLCh) becomes:
//
//   hue        hue + spread * (h - middle), the difference taken the short
//              way round; `middle` is `from` if `from_set`, else where the
//              stuff lies in the biome's world (stuff_hue); `hue` is the
//              middle itself if the stuff does not turn
//   lightness  light_times * L + light_plus
//   chroma     chroma_times * C + chroma_plus; then `tint` of chroma of hue
//              `tint_hue` is mixed in: what is nearly grey takes that hue,
//              what has a colour of its own leans toward it
//   contrast   the steps of lightness of its ramps, times `contrast`
//
// A stuff that the biome leaves alone keeps its world's colours, bit for bit.
struct StuffShift {
    bool turn = false;  // its middle turns to `hue`
    double hue = 0;
    bool from_set = false;  // its middle is said, `from`, rather than its world's
    double from = 0;
    double spread = 1;
    double light_times = 1, light_plus = 0;
    double chroma_times = 1, chroma_plus = 0;
    double tint = 0, tint_hue = 0;
    double contrast = 1;
    // nothing becomes of it
    bool none() const { return !turn && !from_set && spread == 1 && light_times == 1 && light_plus == 0 && chroma_times == 1 && chroma_plus == 0 && tint == 0 && contrast == 1; }
    bool operator==(const StuffShift&) const = default;
};

// A colour of a sky, as written: `#RRGGBB`, or OKLCh lightness (0 to 1),
// chroma and hue (degrees).
struct SkyColour {
    bool lch = false;
    double L = 0, C = 0, H = 0;  // if lch
    uint32_t rgb = 0;            // if not: 0xRRGGBB
    uint32_t rgba() const;       // as an Image holds it (red in the low byte), opaque
    bool operator==(const SkyColour&) const = default;
};

// How much there is of a kind of thing of the detail layer, against the
// biome's world (see details.hpp): `times` as much (0: none), and its
// drifts `wider` (of 1024) wider.
struct Habit {
    std::string kind;
    double times = 1;
    int wider = 0;
    bool operator==(const Habit&) const = default;
};

// A species that a biome grows, and its share.
struct Grows {
    std::string plant;
    double share = 1;
    bool operator==(const Grows&) const = default;
};

struct BiomeRecord {
    std::string name, note;
    int world = 0;  // 0 temperate, 1 pine coast
    SkyColour sky_high, sky_low;
    // by stuff (see stuff_name); a stuff whose shift is none() has no line
    std::array<StuffShift, kStuffs> shift{};
    // in the order of detail_kinds(); a kind not listed is as in its world
    std::vector<Habit> plenty;
    bool snow = false;   // `snowfall on`: snow lies on roofs, walls, objects and poles
    bool lamps = false;  // `lamps lit`: windows, lamps and screens are lit, as at dusk
    // The plants it grows (see flora.hpp), `grows NAME [SHARE]`: each with its share (so many times as many of it as
    // its own record says). A biome that names none grows the four known kinds: tree, pine, bare tree, bush. The
    // records of those that are of one's own travel with the biome (`plants`), so that it is complete in itself; a
    // built-in species and a generated one are known everywhere by their names.
    std::vector<Grows> grows;
    std::vector<PlantRecord> plants;
    bool operator==(const BiomeRecord&) const = default;
};

// Where an archetype turns a knob (see knob_info() in style.hpp).
struct KnobTurn {
    int knob = 0;
    double value = 0;
    bool operator==(const KnobTurn&) const = default;
};

struct ArchetypeRecord {
    std::string name, note;
    std::vector<KnobTurn> turns;  // in the order of the knobs, each knob once; one not named stays at rest
    bool operator==(const ArchetypeRecord&) const = default;
};

struct AxisRecord {
    std::string name, first, second;  // the two archetypes, opposite ends
    bool operator==(const AxisRecord&) const = default;
};

struct Records {
    std::vector<BiomeRecord> biomes;
    std::vector<ArchetypeRecord> archetypes;
    std::vector<AxisRecord> axes;
    std::vector<PlantRecord> plants;  // species of one's own: `define plant NAME ... end` (see flora.hpp)
    const PlantRecord* plant(std::string_view name) const;
    // things and crafts (see craft.hpp): `define object NAME ... end`, `define craft NAME ... end`
    std::vector<ObjectRecord> objects;
    std::vector<CraftRecord> crafts;
    const ObjectRecord* object(std::string_view name) const;
    const CraftRecord* craft(std::string_view name) const;
    // (architectures: `define architecture NAME ... end`, see architecture.hpp)
    std::vector<ArchitectureRecord> architectures;
    const ArchitectureRecord* architecture(std::string_view name) const;
    bool empty() const { return biomes.empty() && archetypes.empty() && axes.empty() && plants.empty() && objects.empty() && crafts.empty() && architectures.empty(); }
    // by name; null if there is none
    const BiomeRecord* biome(std::string_view name) const;
    const ArchetypeRecord* archetype(std::string_view name) const;
    const AxisRecord* axis(std::string_view name) const;
    bool operator==(const Records&) const = default;
};

// ------------------------------------------------------------ the text ----
//
// A line that starts with # is a note to the reader, and blank lines are
// skipped. A record is
//
//   define biome NAME          ... lines ...  end
//   define archetype NAME      ... lines ...  end
//   define axis NAME FIRST SECOND             (one line)
//
// The lines of a biome: `note TEXT`, `like NAME` (first: a copy of that
// biome, which later lines change), `world temperate` or `world pine coast`,
// `sky HIGH LOW` (each colour `#RRGGBB` or `L C H`), a line per stuff
// (`grass hue 97 spread -3 light times 1.6 minus 0.391 chroma times 0.78`:
// any of hue H, from F, spread S, light [times K] [plus D | minus D], chroma
// [times K] [plus D | minus D], tint A toward H, contrast K), `plenty KIND
// TIMES [WIDER]`, `snowfall on` and `lamps lit`. The lines of an archetype:
// `note TEXT`, `like NAME`, and `KNOB VALUE` for the knobs it turns. A biome
// says its world, unless it is `like` another. Names are small letters,
// digits, `-` and `_` (a biome's may have single spaces).
//
// Numbers are written with a dot and read without the locale; a record is
// written with the shortest numbers that read back as the same doubles.

// Reads records from text. `known` (if any) holds records the text may name
// in `like` and must agree with: a name defined both there and here must be
// the same record. The built-in records are always known, and their names
// are taken. False, and an error that names the line and what is wrong, if
// the text is not records.
bool read_records(std::string_view text, Records& out, std::string& error, const Records* known = nullptr);

// Reads records line by line, from a text that has other lines too (a map:
// see read_map). Give it every line that open() says is its, and every line
// that starts with `define`.
class RecordReader {
public:
    explicit RecordReader(const Records* known = nullptr);
    ~RecordReader();
    RecordReader(const RecordReader&) = delete;
    RecordReader& operator=(const RecordReader&) = delete;
    // Line `number` (from 1) of the text. False, and why (with the line), if it is wrong.
    bool line(int number, std::string_view text, std::string& error);
    // Within a record: the next line is the reader's too.
    bool open() const;
    // The record it is within, for a message: "the biome 'ember' (line 12)".
    std::string open_record() const;
    // At the end of the text. False, and why, if a record has no end, or an
    // axis names what is not an archetype.
    bool finish(std::string& error);
    const Records& records() const;

    struct Impl;  // (its workings: see archetypes.cpp)

private:
    Impl* impl_;
};

// A record as text, in its canonical form: the lines that read back as the
// same record, in a set order, with every number as short as it can be.
std::string write_record(const BiomeRecord& r);
std::string write_record(const ArchetypeRecord& r);
std::string write_record(const AxisRecord& r);
// All of them: the biomes, then the archetypes, then the axes.
std::string write_records(const Records& r);

// Adds `more` to `into`. A record whose name `into` has already is skipped
// if it is the same, and refused if not: false, and why.
bool merge_records(Records& into, const Records& more, std::string& error);

// The built-in records: the file, as it is in the source, and what it holds
// (nine biomes, ten archetypes and five axes, in their order).
const char* builtin_text();
const Records& builtin_records();
// The sample records of docs/tiles/archetypes_sample.txt.
const char* sample_text();

// A record by name, in `own` (if any) or else among the built-in ones, or
// one of the generator (`generated-N`: see below); null if there is none.
const BiomeRecord* find_biome_record(std::string_view name, const Records* own = nullptr);
const ArchetypeRecord* find_archetype_record(std::string_view name, const Records* own = nullptr);

// ---------------------------------------------------------- the registry --

// The number of a biome for Tint::biome: a built-in biome keeps its number
// (0 to 8, in their order); another one is registered, and numbered on from
// there in the order they come. The same record always gets the same number.
// -1 (and nothing is registered) if the record takes the name of a built-in
// biome but is another one.
int register_biome(const BiomeRecord& r);
// The record of a biome by its number; a number beyond them counts as the
// nearest (as biome_of does).
const BiomeRecord& biome_record(int number);
// How many biomes have numbers: the built-in ones and those registered.
int biome_count();

// ------------------------------------------------------ styles by hand ----
//
// A style mixed by hand blends the turns of archetypes with weights, as a
// seed blends them (in logarithms for the knobs that scale), without the
// seed's own moves: `mix lush:0.6 tidy:0.4`. A weight is above 0 and at most
// 2 (above 1 goes past the archetype); every knob stays within its range, and
// the families of things of the detail layer stay calm, as for every style.
// The order of the parts does not matter.

struct MixPart {
    std::string archetype;
    double weight = 1;
    bool operator==(const MixPart&) const = default;
};

struct StyleMix {
    std::vector<MixPart> parts;  // as written; each archetype once
    bool empty() const { return parts.empty(); }
    bool operator==(const StyleMix&) const = default;
};

// "mix lush:0.6 tidy:0.4". False, and why, if the text is not a mix: a part
// is not NAME:WEIGHT, a weight is out of its range, or a name comes twice.
// (Whether the names are archetypes is for mix_knobs to say.)
bool read_mix(std::string_view text, StyleMix& out, std::string& error);
std::string write_mix(const StyleMix& m);
// The knobs of a mix, each within its range (see knob_info()): the blend of
// the turns of its parts, the archetypes of those names in `own` or else
// built in. False, and why, if a part names no archetype.
bool mix_knobs(const StyleMix& m, const Records* own, Knobs& out, std::string& error);
// The style of a mix (see style_from_knobs), named by its parts.
bool make_mix(const StyleMix& m, const Records* own, Style& out, std::string& error);
// The number for Tint::style of the style of a mix, registered (see
// register_style).
bool mix_style(const StyleMix& m, const Records* own, int64_t& style, std::string& error);

// ------------------------------------------------------- from a seed ----
//
// A seed makes a biome by abstract rules rather than from a real place, so
// that it may have no equal on earth:
//
//   * a scheme of colour harmony and a key hue: analogous (the key and its
//     neighbours 30 degrees either way), complementary (the key and its
//     opposite), split-complementary (the key and the two neighbours of its
//     opposite), a triad (three hues 120 degrees apart) or a square (four, 90
//     apart). Every family of stuffs takes a hue of the scheme: the greens
//     (grass, moss, leaf) the key; the soil (earth, sand, fallen leaves,
//     straw), the water (and ice), wood, brick, the metals and the sky
//     others; stone stays nearly grey, tinted toward one of them; the
//     accents (flowers, the caps of toadstools, dye) are set against the
//     greens;
//   * a plan of lightness that keeps the grounds that meet apart (one of a
//     few orders: sand light, grass in the middle, earth darker, the water
//     darker still or between the grass and the sand; or a dark lawn on pale
//     earth), with calm masses and strong accents; each stuff then gets the
//     shift that brings its middle there and keeps its own differences (the
//     sunlit grass stays lighter than the grass in shade);
//   * habits: more of a few kinds of things, fewer of a few others, calm as a
//     whole; snow on the roofs now and then where the world is cold and
//     light, lit lamps where the sky is dark;
//   * a note in words, from the colours as they are drawn: "violet grass,
//     teal earth, amber water, gold flowers, blue crowns".
//
// It is legible by construction, and checked anyway: the rules of
// legibility.hpp are measured on its inks in the classic style and in the
// style of its seed. What fails is repaired by moving lightness apart (and
// chroma, for the accents and the masses); if that is not enough it is drawn
// again from a fork of the seed. All of it is deterministic.
//
// The generated biome of seed N is named `generated-N`; the generator alone
// may use that name (a record of one's own of that name is refused, unless it
// is that very record, as `--print` writes it). A map says `biome
// generated-42`, or `biome generated` for the generated biome of its own
// seed. The world it is painted over comes from the seed too.
//
// An archetype from a seed, `generated-N`, is a lean of style: a few knobs
// turned strongly, toward the wide limits of the loose mode (below), and a few
// more a little. It can be mixed (`style mix generated-7:1 tidy:0.5`) and
// printed.

constexpr int kSchemes = 5;
// "analogous", "complementary", "split-complementary", "triad", "square"
const char* scheme_name(int scheme);

// "generated-42"
std::string generated_name(uint64_t seed);
// Is the name taken by the generator: "generated", or one that starts with
// "generated-"?
bool generator_name(std::string_view name);
// The seed of a name of the generator: N for `generated-N` (a whole number),
// `own` (a map's own seed) for "generated" alone. False for any other name.
bool generated_seed(std::string_view name, uint64_t own, uint64_t& seed);

// What the generator made of a seed, and how.
struct GeneratedBiome {
    BiomeRecord record;
    int scheme = 0;      // see scheme_name
    double key_hue = 0;  // degrees
    int repairs = 0;     // rounds of repair the draw that was kept needed
    int draws = 1;       // draws made (1: the first one was kept)
    bool legible = true; // false if no draw passed every rule (then the one that came nearest is kept)
};
// The biome of a seed: over the world that the seed chooses, or over `world`
// (0 or 1) if one is given. Made anew each time (see generated_biome).
GeneratedBiome generate_biome(uint64_t seed, int world = -1);
// The record of `generated-N`, made once and kept: the reference stays good.
const BiomeRecord& generated_biome(uint64_t seed);
// ... with how it was made (its scheme, and the repairs and draws it took).
const GeneratedBiome& generated_biome_info(uint64_t seed);
// The scheme of `generated-N`, in words: "triad, key hue 212".
std::string generated_scheme(uint64_t seed);
// The archetype of a seed, `generated-N`, made once and kept.
const ArchetypeRecord& generated_archetype(uint64_t seed);

// ------------------------------------------------------ the loose mode ----
//
// Freedom loosens a map's biome, its style, or both, from 0 (today's look,
// bit for bit) to 1 (the rules of legibility alone). A map says `freedom 0.5`
// for both, or `freedom 0.25 0.75` for the biome and the style apart; on the
// command line `--freedom 0.5` or `--freedom "0.25 0.75"`.
//
//   * The biome at freedom B blends toward the generated biome of the map's
//     seed painted over the same world, by B: every field of every stuff
//     shift (the hues the short way round, `from` included), the habits in
//     logarithms, and the sky; snowfall and lamps are the nearer end's. At B =
//     1 it is that generated biome: only the rules remain of the biome it
//     was. The blend is repaired by the rules as a generated biome is (in the
//     classic style and in the map's), registered, and named after how it was
//     made: "autumn, freedom 0.5, seed 42". With a loose style, a biome at
//     freedom 0 stays as it is, unless the loose style makes it break a rule:
//     then it is repaired as well.
//   * The style at freedom S (see loose_style in style.hpp) is the seed's
//     style blended as before, plus the seed's generated archetype at weight
//     S; every knob's range widens toward its wide limits (in logarithms for
//     a knob that scales), and the seed's own moves grow, as S grows.
//
// Freedom works with every biome (built in, generated or of one's own) and
// with the style of a seed; with a mix, or the classic style, it loosens the
// biome alone.

struct Freedom {
    double biome = 0, style = 0;  // each 0 to 1
    bool none() const { return biome == 0 && style == 0; }
    bool operator==(const Freedom&) const = default;
};
// "0.5" (both), or "0.25 0.75" (the biome, then the style). False, and why,
// if it is not one or two numbers from 0 to 1.
bool read_freedom(std::string_view text, Freedom& out, std::string& error);
// "0.5" if both are alike, else "0.25 0.75"
std::string write_freedom(const Freedom& f);

// The biome `base` at freedom `freedom` (0 to 1) for a map of seed `seed`
// whose tiles are drawn in style `style` (as Tint::style has it), repaired by
// the rules in the classic style and in that one. At freedom 0 it is `base`
// itself, unless it breaks a rule there (in a loose style, say): then it is
// `base` repaired.
// `rounds` and `draws` (if any) say how many rounds of repair the blend that was
// kept took, and how many blends were drawn (1: the first was kept).
BiomeRecord loose_biome(const BiomeRecord& base, uint64_t seed, double freedom, int64_t style = -1, int* rounds = nullptr, int* draws = nullptr);
// The number of that biome for Tint::biome, registered and kept: the same
// arguments give the same number without making it again.
int loose_biome_number(const BiomeRecord& base, uint64_t seed, double freedom, int64_t style = -1);

}  // namespace spritegen::tiles
