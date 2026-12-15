// Tile generator: plants as records (see flora.hpp): the text of a record,
// read and written; the built-in species; what a biome grows.
#include "spritegen/tiles/flora.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <mutex>

#include "flora_internal.hpp"
#include "flora_read.hpp"
#include "spritegen/tiles/archetypes.hpp"

namespace spritegen::tiles {

namespace {

const char* const kCourseNames[kStemCourses] = {"straight", "lean", "bow", "wavy", "zigzag", "spiral", "arch"};
const char* const kArmNames[kArmWays] = {"none", "top", "whorls", "alternate", "fork", "wild"};
const char* const kAttitudeNames[4] = {"rise", "level", "droop", "square"};
const char* const kWhereNames[kPlantPlaces] = {"at top", "at tips", "along arms", "around stem", "at foot", "under"};
const char* const kKindNames[kPlantPartKinds] = {"mass", "tiers", "cap", "shelf", "plate", "pod", "tube", "bell", "spike", "orb"};
const char* const kProfileNames[kTierProfiles] = {"cone", "column", "lens", "funnel", "hourglass"};
const char* const kOpenNames[kMassOpens] = {"below", "above", "left", "right"};
const char* const kRoleNames[kPlantRoles] = {"leaf", "needle", "bark", "pine bark", "pale bark", "fruit", "white", "yellow", "pink", "violet", "red", "glow", "crystal", "flesh", "moss"};
const char* const kSectionNames[kSections] = {"round", "square", "flat", "ribbed", "hollow", "pads"};
const char* const kRunNames[kStemRuns] = {"smooth", "beads", "drums", "waist", "club"};
const char* const kTopNames[kStemTops] = {"point", "round", "flat", "open"};
const char* const kFootNames[kFootKinds] = {"plain", "flared", "fins", "stilts", "bulb", "mound", "floats"};
const char* const kMarkNames[kMarkKinds] = {"none", "streaks", "rings", "scales", "spots", "ribs", "bands", "thorns", "veins"};
// The forms of the kinds of part (a kind without forms: none listed)
const char* const kCapForms[] = {"dome", "disc", "bell", "cone", "funnel", "umbrella"};
const char* const kShelfForms[] = {"alternate", "side", "spiral"};
const char* const kPodForms[] = {"ball", "egg", "drop", "spindle"};
const char* const kTubeForms[] = {"straight", "trumpet"};
const char* const kSpikeForms[] = {"single", "fan", "burst"};
// (the grounds of the top-down view on which a plant may stand)
const char* const kGrounds[] = {"grass", "forest", "dirt", "sand", "cracked", "snow"};

const char* const kPlantKeys = "note, like, habit, height, stems, stem, section, top, foot, course, arms, order, bears, fruit, bark, marks, on, thick, plenty, drifts, end";

// ------------------------------------------------------------- numbers --

enum class Number { ok, bad, infinite };

Number read_double(std::string_view token, double& out) {
    std::string_view t = token;
    if (!t.empty() && t[0] == '+') t.remove_prefix(1);
    if (t.empty() || t[0] == '+') return Number::bad;
    double v = 0;
    const auto [end, ec] = std::from_chars(t.data(), t.data() + t.size(), v);
    if (end != t.data() + t.size()) return Number::bad;
    if (ec == std::errc::result_out_of_range) return Number::infinite;
    if (ec != std::errc()) return Number::bad;
    if (!std::isfinite(v)) return Number::infinite;
    out = v == 0 ? 0.0 : v;
    return Number::ok;
}

std::string number_text(double v) {
    char buf[64];
    const auto [end, ec] = std::to_chars(buf, buf + sizeof buf, v == 0 ? 0.0 : v);
    return ec == std::errc() ? std::string(buf, end) : std::string("0");
}

std::vector<std::string_view> words_of(std::string_view s) {
    std::vector<std::string_view> out;
    for (std::size_t pos = 0; pos < s.size();) {
        const std::size_t a = s.find_first_not_of(" \t\r", pos);
        if (a == std::string_view::npos) break;
        const std::size_t e = s.find_first_of(" \t\r", a);
        out.push_back(s.substr(a, e == std::string_view::npos ? std::string_view::npos : e - a));
        pos = e == std::string_view::npos ? s.size() : e;
    }
    return out;
}

std::string_view trimmed(std::string_view s) {
    const std::size_t a = s.find_first_not_of(" \t\r");
    if (a == std::string_view::npos) return {};
    return s.substr(a, s.find_last_not_of(" \t\r") - a + 1);
}

// The words of a line, read one after another.
struct Cursor {
    const std::vector<std::string_view>& w;
    std::string& why;
    std::size_t at = 1;
    bool done() const { return at >= w.size(); }
    std::string_view peek() const { return done() ? std::string_view() : w[at]; }
    bool take(std::string_view word) {
        if (peek() != word) return false;
        ++at;
        return true;
    }
    bool numeric() const {
        double v = 0;
        return !done() && read_double(w[at], v) != Number::bad;
    }
    bool number(const std::string& what, double lo, double hi, double& v) {
        const std::string range = "from " + number_text(lo) + " to " + number_text(hi);
        if (done()) {
            why = what + " wants a number (" + range + ")";
            return false;
        }
        double got = 0;
        const Number n = read_double(w[at], got);
        if (n == Number::bad) {
            why = "'" + std::string(w[at]) + "' is not a number: " + what + " is a number " + range;
            return false;
        }
        if (n == Number::infinite || got < lo || got > hi) {
            why = what + " " + std::string(w[at]) + ": " + range;
            return false;
        }
        v = got;
        ++at;
        return true;
    }
    bool whole(const std::string& what, int lo, int hi, int& v) {
        double got = 0;
        if (!done() && read_double(w[at], got) == Number::ok && got != std::floor(got)) {
            why = what + " " + std::string(w[at]) + ": a whole number from " + std::to_string(lo) + " to " + std::to_string(hi);
            return false;
        }
        if (!number(what, lo, hi, got)) return false;
        v = static_cast<int>(got);
        return true;
    }
    // "left over" words
    bool end(const std::string& form) {
        if (done()) return true;
        why = "'" + std::string(w[at]) + "' is not expected here: " + form;
        return false;
    }
};

std::string all_roles() {
    std::string list;
    for (int r = 0; r < kPlantRoles; ++r) list += (list.empty() ? "" : ", ") + std::string(kRoleNames[r]);
    return list;
}

// A colour: the words up to `stop` (or to the end of the line), any of the roles.
bool colour_of(Cursor& c, const std::string& what, std::string_view stop, PlantRole& out) {
    std::string name;
    std::size_t k = c.at;
    for (; k < c.w.size() && c.w[k] != stop; ++k) name += (name.empty() ? "" : " ") + std::string(c.w[k]);
    for (int r = 0; r < kPlantRoles; ++r)
        if (name == kRoleNames[r]) {
            out = static_cast<PlantRole>(r);
            c.at = k;
            return true;
        }
    c.why = name.empty() ? what + " says its colour: one of " + all_roles() : "'" + name + "' is not a colour for " + what + " (there are: " + all_roles() + ")";
    return false;
}

// `of COLOUR` at the end of a line.
bool last_colour(Cursor& c, const std::string& what, PlantRole& out) {
    if (!c.take("of")) {
        c.why = what + " says its colour last: of COLOUR (" + all_roles() + ")";
        return false;
    }
    return colour_of(c, what, std::string_view(), out) && c.end("the colour ends the line");
}

std::string grounds_text(const std::string& list) { return list.empty() ? "nowhere" : list; }

bool grounds_of(Cursor& c, const std::string& what, bool may_be_none, std::string& out) {
    if (c.done()) {
        c.why = what + " says grounds: grass, forest, dirt, sand, cracked, snow";
        return false;
    }
    std::string list;
    if (may_be_none && c.w.size() == 2 && c.w[1] == "nowhere") {
        out.clear();
        return true;
    }
    // (in the order of the grounds, each once)
    std::vector<bool> has(std::size(kGrounds), false);
    for (; !c.done(); ++c.at) {
        bool known = false;
        for (std::size_t g = 0; g < std::size(kGrounds); ++g)
            if (c.w[c.at] == kGrounds[g]) known = has[g] = true;
        if (!known) {
            c.why = "'" + std::string(c.w[c.at]) + "' is not a ground a plant stands on (there are: grass, forest, dirt, sand, cracked, snow" + (may_be_none ? "; or nowhere" : "") + ")";
            return false;
        }
    }
    for (std::size_t g = 0; g < std::size(kGrounds); ++g)
        if (has[g]) list += (list.empty() ? "" : " ") + std::string(kGrounds[g]);
    out = list;
    return true;
}

// ---------------------------------------------------------------- marks --

const char* const kMarksForm = "marks none | marks KIND [N] in COLOUR; KIND: streaks, rings, scales, spots, ribs, bands, thorns, veins";

// A mark: KIND [N] in COLOUR, the colour up to `stop`.
bool mark_of(Cursor& c, std::string_view stop, PlantMark& m) {
    m = PlantMark{};
    bool known = false;
    for (int k = 1; k < kMarkKinds && !known; ++k)
        if (c.take(kMarkNames[k])) m.kind = static_cast<MarkKind>(k), known = true;
    if (!known) {
        c.why = c.done() ? std::string("a mark says what it is: ") + kMarksForm : "'" + std::string(c.peek()) + "' is not a mark (" + kMarksForm + ")";
        return false;
    }
    if (c.numeric() && !c.whole(std::string("how many ") + kMarkNames[static_cast<int>(m.kind)] + " there are (0: by its size)", 0, 64, m.count)) return false;
    if (!c.take("in")) {
        c.why = std::string("a mark says its colour: ") + kMarkNames[static_cast<int>(m.kind)] + " in COLOUR (" + all_roles() + ")";
        return false;
    }
    return colour_of(c, "a mark", stop, m.role);
}

std::string mark_text(const PlantMark& m) {
    return std::string(kMarkNames[static_cast<int>(m.kind)]) + (m.count ? " " + std::to_string(m.count) : std::string()) + " in " + kRoleNames[static_cast<int>(m.role)];
}

// ------------------------------------------------------------- sections --

const char* const kSectionForm =
    "section round | square | flat [thin K] [twist T] | ribbed N [deep D] | hollow [K] [inside COLOUR] | pads N [fork] [thick K] (pads: the stem alone)";

bool section_of(Cursor& c, BodySection& s, bool stem) {
    s = BodySection{};
    bool known = false;
    for (int k = 0; k < kSections && !known; ++k)
        if (c.take(kSectionNames[k])) s.kind = static_cast<Section>(k), known = true;
    if (!known) {
        c.why = c.done() ? std::string("a section says what it is: ") + kSectionForm : "'" + std::string(c.peek()) + "' is not a section (" + kSectionForm + ")";
        return false;
    }
    switch (s.kind) {
        case Section::flat:
            s.k = 0.2;
            for (;;) {
                if (c.take("thin")) {
                    if (!c.number("how thin a flat body is, in shares of its width", 0.05, 0.6, s.k)) return false;
                } else if (c.take("twist")) {
                    if (!c.number("how many turns a flat body twists over its length", -4, 4, s.twist)) return false;
                } else break;
            }
            return true;
        case Section::ribbed:
            s.k = 0.3;
            if (!c.whole("the ribs of a ribbed body", 3, 16, s.n)) return false;
            return !c.take("deep") || c.number("how deep the grooves between its ribs are, in shares of its girth", 0.05, 0.7, s.k);
        case Section::hollow:
            s.k = 0.6;
            if (c.numeric() && !c.number("the share of the girth of a hollow body that is open", 0.2, 0.9, s.k)) return false;
            if (c.take("inside")) {
                s.inside_set = true;
                return colour_of(c, "the inside of a hollow body", std::string_view(), s.inside);
            }
            return true;
        case Section::pads:
            if (!stem) {
                c.why = "arms are not made of pads: a stem is (section pads N in its own line)";
                return false;
            }
            s.k = 0.3;
            if (!c.whole("the pads of a stem (with fork: the levels of the fork)", 1, 8, s.n)) return false;
            for (;;) {
                if (c.take("fork")) s.fork = true;
                else if (c.take("thick")) {
                    if (!c.number("how thick a pad is, in shares of its width", 0.1, 1, s.k)) return false;
                } else break;
            }
            if (s.fork && s.n > 5) {
                c.why = "a fork of pads has 5 levels at most";
                return false;
            }
            return true;
        default: return true;
    }
}

std::string section_text(const BodySection& s) {
    std::string t = kSectionNames[static_cast<int>(s.kind)];
    const auto num = [](double v) { return number_text(v); };
    switch (s.kind) {
        case Section::flat:
            if (s.k != 0.2) t += " thin " + num(s.k);
            if (s.twist != 0) t += " twist " + num(s.twist);
            break;
        case Section::ribbed: t += " " + std::to_string(s.n) + (s.k != 0.3 ? " deep " + num(s.k) : std::string()); break;
        case Section::hollow:
            if (s.k != 0.6) t += " " + num(s.k);
            if (s.inside_set) t += std::string(" inside ") + kRoleNames[static_cast<int>(s.inside)];
            break;
        case Section::pads:
            t += " " + std::to_string(s.n) + (s.fork ? " fork" : "") + (s.k != 0.3 ? " thick " + num(s.k) : std::string());
            break;
        default: break;
    }
    return t;
}

// ---------------------------------------------------------------- lines --

bool attitude_of(Cursor& c, PlantRecord& r) {
    if (c.take("rise")) {
        r.attitude = Attitude::rise;
        return c.number("how far the arms rise, in degrees (below 0: they run down)", -80, 89, r.attitude_by);
    }
    if (c.take("level")) {
        r.attitude = Attitude::level;
        return true;
    }
    if (c.take("droop")) {
        r.attitude = Attitude::droop;
        if (!c.number("how far the arms droop, in their lengths", 0.05, 3, r.attitude_by)) return false;
        return !c.take("crest") || c.number("how high drooping arms rise before they hang, in their lengths", 0, 1, r.crest);
    }
    if (c.take("square")) {
        r.attitude = Attitude::square;
        r.attitude_by = 0.4;
        if (c.take("up")) return c.number("how far square arms turn up, in tiles", 0.05, 2, r.attitude_by);
        return true;
    }
    return true;
}

const char* const kArmsForm =
    "arms none | top N [M] long L [HOW] | whorls W [W2] of N [M] long L [from F] [shrink K] [HOW] | alternate N [M] long L [from F] [shrink K] [HOW] | fork LEVELS long L angle A "
    "[shrink K] | wild long L wide W; HOW: rise DEGREES, level, droop D [crest C], square [up U]; then [section SECTION] (the section of the arms)";

// The section of the arms, last on the line.
bool arm_section_of(Cursor& c, PlantRecord& r) {
    if (!c.take("section")) return c.end(kArmsForm);
    return section_of(c, r.arm_section, false) && c.end(kArmsForm);
}

bool arms_line(Cursor& c, PlantRecord& r) {
    r.arms = Arms::none;
    r.arms_lo = r.arms_hi = r.whorls_lo = r.whorls_hi = 0;
    r.arm_long = 0, r.arm_from = 0.4, r.arm_shrink = 1, r.arm_angle = 0, r.arm_wide = 0;
    r.attitude = Attitude::level;
    r.attitude_by = 0;
    r.crest = 0.4;
    r.arm_section = BodySection{};
    const auto range = [&](const std::string& what, int lo, int hi, int& a, int& b) {
        if (!c.whole(what, lo, hi, a)) return false;
        b = a;
        if (c.numeric() && !c.whole(what + ", at most", a, hi, b)) return false;
        return true;
    };
    const auto longs = [&] {
        if (!c.take("long")) {
            c.why = "arms say how long they are: long L, in tiles (" + std::string(kArmsForm) + ")";
            return false;
        }
        return c.number("how long the arms are, in tiles", 0.03, 2.5, r.arm_long);
    };
    const auto up_the_stem = [&] {
        for (;;) {
            if (c.take("from")) {
                if (!c.number("from which share of the stem's height the arms grow", 0, 1, r.arm_from)) return false;
            } else if (c.take("shrink")) {
                if (!c.number("how many times as long each next arm is", 0.3, 1.6, r.arm_shrink)) return false;
            } else break;
        }
        return attitude_of(c, r);
    };
    if (c.take("none")) return c.end(kArmsForm);
    if (c.take("top")) {
        r.arms = Arms::top;
        return range("the arms of a wheel", 1, 16, r.arms_lo, r.arms_hi) && longs() && attitude_of(c, r) && arm_section_of(c, r);
    }
    if (c.take("whorls")) {
        r.arms = Arms::whorls;
        if (!range("the whorls", 1, 8, r.whorls_lo, r.whorls_hi)) return false;
        if (!c.take("of")) {
            c.why = "whorls say how many arms each has: whorls 3 of 5 long 0.5";
            return false;
        }
        return range("the arms of a whorl", 1, 12, r.arms_lo, r.arms_hi) && longs() && up_the_stem() && arm_section_of(c, r);
    }
    if (c.take("alternate")) {
        r.arms = Arms::alternate;
        return range("alternate arms", 1, 16, r.arms_lo, r.arms_hi) && longs() && up_the_stem() && arm_section_of(c, r);
    }
    if (c.take("fork")) {
        r.arms = Arms::fork;
        if (!c.whole("the levels of a fork", 1, 6, r.arms_lo) || !longs()) return false;
        r.arms_hi = r.arms_lo;
        r.arm_shrink = 0.75;
        if (!c.take("angle")) {
            c.why = "a fork says its angle: fork 3 long 0.5 angle 28 (degrees to each side)";
            return false;
        }
        if (!c.number("the angle of a fork, in degrees to each side", 0, 90, r.arm_angle)) return false;
        if (c.take("shrink") && !c.number("how many times as long each next level of a fork is", 0.3, 1.3, r.arm_shrink)) return false;
        return arm_section_of(c, r);
    }
    if (c.take("wild")) {
        r.arms = Arms::wild;
        if (!longs()) return false;
        if (!c.take("wide")) {
            c.why = "wild arms say how far they reach to each side: wild long 0.9 wide 0.45";
            return false;
        }
        return c.number("how far wild arms reach to each side, in tiles", 0.1, 1.6, r.arm_wide) && c.end(kArmsForm);
    }
    c.why = c.done() ? std::string("arms says how the plant branches: ") + kArmsForm : "'" + std::string(c.peek()) + "' is not a way of branching (" + kArmsForm + ")";
    return false;
}

const char* const kCourseForm = "course straight | lean BY | bow BY | wavy BY [bends N] | zigzag BY [bends N] | spiral BY [turns N] | arch SPAN";

bool course_line(Cursor& c, PlantRecord& r) {
    r.course = StemCourse::straight;
    r.course_by = 0;
    r.course_n = 0;
    const auto count = [&](std::string_view key, const std::string& what, int lo, int hi, int usual) {
        r.course_n = usual;
        return !c.take(key) || c.whole(what, lo, hi, r.course_n);
    };
    if (c.take("straight")) return c.end(kCourseForm);
    if (c.take("lean")) {
        r.course = StemCourse::lean;
        return c.number("how far the stem leans, in shares of its height", 0, 1.5, r.course_by) && c.end(kCourseForm);
    }
    if (c.take("bow")) {
        r.course = StemCourse::bow;
        return c.number("how far the stem bows, in shares of its height", 0, 1, r.course_by) && c.end(kCourseForm);
    }
    if (c.take("wavy")) {
        r.course = StemCourse::wavy;
        return c.number("how far the waves of the stem go, in shares of its height", 0, 0.6, r.course_by) && count("bends", "the bends of a wavy stem", 1, 12, 2) && c.end(kCourseForm);
    }
    if (c.take("zigzag")) {
        r.course = StemCourse::zigzag;
        return c.number("how far the stem steps aside, in shares of its height", 0, 0.6, r.course_by) && count("bends", "the bends of a zigzag stem", 2, 16, 4) && c.end(kCourseForm);
    }
    if (c.take("spiral")) {
        r.course = StemCourse::spiral;
        return c.number("how wide the spiral winds, in shares of its height", 0, 0.6, r.course_by) && count("turns", "the turns of a spiral", 1, 10, 2) && c.end(kCourseForm);
    }
    if (c.take("arch")) {
        r.course = StemCourse::arch;
        return c.number("how far away an arch comes back to the ground, in tiles", 0.1, 3.5, r.course_by) && c.end(kCourseForm);
    }
    c.why = c.done() ? std::string("course says how a stem runs: ") + kCourseForm : "'" + std::string(c.peek()) + "' is not a course (" + kCourseForm + ")";
    return false;
}

const char* const kBearsForm =
    "bears KIND WHERE [N [M]] [wide W] [tall H] [deep D] ... [float G] [marks KIND [N] in COLOUR] of COLOUR | bears nothing; KIND: mass, tiers, cap, shelf, plate, pod, tube, bell, spike, orb; "
    "WHERE: at top [N [M]], at tips [N [M]], along arms N [M], around stem N [M] [from F], at foot N [M], under [N [M]] (a mass: one at a top or a tip)";

// What a kind of part says of itself beyond its sizes: a mass, its outline; tiers, their profile; the other kinds,
// their form (cap: dome, disc, bell, cone, funnel, umbrella; shelf: alternate, side, spiral; pod: ball, egg, drop,
// spindle; tube: straight, trumpet; spike: single, fan, burst), a spike its faces, an orb its threads, a pod that it
// hangs.
const char* kind_options(PlantPartKind k) {
    switch (k) {
        case PlantPartKind::mass: return "wide W tall H [deep D] [shape S] [flat below B] [flat above A] [hollow K [open SIDE [G]]] [shrink K]";
        case PlantPartKind::tiers: return "wide W [tall H] [profile P] [spaced G] [plates]";
        case PlantPartKind::cap: return "wide W [tall H] [deep D] [dome | disc | bell | cone | funnel | umbrella] [shrink K]";
        case PlantPartKind::shelf: return "wide W [tall H] [deep D] [alternate | side | spiral] [shrink K]";
        case PlantPartKind::pod: return "wide W [tall H] [deep D] [ball | egg | drop | spindle] [hangs] [shrink K]";
        case PlantPartKind::tube: return "wide W [tall H] [straight | trumpet] [shrink K]";
        case PlantPartKind::spike: return "wide W [long L] [single | fan | burst] [faces N] [shrink K]";
        case PlantPartKind::orb: return "wide W [rays N] [shrink K]";
        default: return "wide W [tall H] [deep D] [shrink K]";
    }
}

bool bears_line(Cursor& c, PlantRecord& r, flora_detail::PlantLines& state) {
    if (!state.bears) r.bears.clear();  // (what `like` brought goes with the first line of its own)
    state.bears = true;
    if (c.take("nothing")) {
        r.bears.clear();
        return c.end(kBearsForm);
    }
    PlantPart p;
    bool known = false;
    for (int k = 0; k < kPlantPartKinds && !known; ++k)
        if (c.take(kKindNames[k])) p.kind = static_cast<PlantPartKind>(k), known = true;
    if (!known) {
        c.why = c.done() ? std::string("bears says a part: ") + kBearsForm
                         : "'" + std::string(c.peek()) + "' is not a part a plant bears (mass, tiers, cap, shelf, plate, pod, tube, bell, spike, orb; " + kBearsForm + ")";
        return false;
    }
    const bool mass = p.kind == PlantPartKind::mass, tiers = p.kind == PlantPartKind::tiers;
    const std::string kind = kKindNames[static_cast<int>(p.kind)];
    const int most = mass || tiers ? 12 : 24;  // (how many at a place: a cluster of the other kinds may be larger)
    if (tiers) p.tall = 0, p.count = p.count_hi = 3;
    if (!mass && !tiers) p.tall = 0, p.from = 0.3;
    // how many: N [M], from N on the small individuals to M on the large
    const auto counts = [&](bool wanted, int most) {
        if (!wanted && !c.numeric()) return true;
        const std::string what = mass ? "how many masses there are at the place" : (tiers ? "how many tiers there are to a stack" : "how many " + kind + "s there are at the place");
        if (!c.whole(what, 1, most, p.count)) return false;
        p.count_hi = p.count;
        return !c.numeric() || c.whole(what + ", at most", p.count, most, p.count_hi);
    };
    // where
    const char* const places = "a part sits at top, at tips, at foot N, along arms N, around stem N or under";
    if (c.take("at")) {
        if (c.take("top")) p.where = PlantPartWhere::top;
        else if (c.take("tips")) p.where = PlantPartWhere::tips;
        else if (c.take("foot")) p.where = PlantPartWhere::foot;
        else {
            c.why = places;
            return false;
        }
        if (!counts(p.where == PlantPartWhere::foot, most)) return false;
    } else if (c.take("along")) {
        if (!c.take("arms")) {
            c.why = places;
            return false;
        }
        p.where = PlantPartWhere::along_arms;
        if (!counts(true, mass ? 8 : most)) return false;
    } else if (c.take("around")) {
        if (!c.take("stem")) {
            c.why = places;
            return false;
        }
        p.where = PlantPartWhere::around_stem;
        if (!counts(true, most)) return false;
        p.from = mass ? 0.4 : (tiers ? 0.12 : 0.3);
        if (c.take("from") && !c.number("from which share of the stem's height the part sits", 0, 0.95, p.from)) return false;
    } else if (c.take("under")) {
        p.where = PlantPartWhere::under;
        if (!counts(false, most)) return false;
    } else {
        c.why = "a part says where it sits: at top, at tips, at foot N, along arms N, around stem N or under (" + std::string(kBearsForm) + ")";
        return false;
    }
    bool wide = false, tall = false, open = false;
    const auto form = [&](const char* const* names, int n) {
        for (int k = 0; k < n; ++k)
            if (c.take(names[k])) {
                p.form = k;
                return true;
            }
        return false;
    };
    while (!c.done() && c.peek() != "of") {
        if (c.take("wide")) {
            if (!c.number(mass ? "how wide a mass is, in tiles" : (tiers ? "how wide the widest tier is, in tiles" : "how wide a " + kind + " is, in tiles"), 0.03, 3, p.wide)) return false;
            wide = true;
        } else if (c.take("tall") || c.take("long")) {
            if (!c.number(mass ? "how tall a mass is, in tiles" : (tiers ? "how tall a stack of tiers over a top or a tip stands (one tier on an arm is), in tiles" : "how tall (or long) a " + kind + " is, in tiles"), 0.03, 3,
                          p.tall))
                return false;
            tall = true;
        } else if (!tiers && c.take("deep")) {
            if (!c.number("how deep a " + kind + " is, in tiles", 0.03, 3, p.deep)) return false;
        } else if (!tiers && c.take("shrink")) {
            if (!c.number("how many times the size of the one before each next " + kind + " is", 0.3, 1.6, p.shrink)) return false;
        } else if (c.take("float")) {
            if (!c.number("how far a part floats from what carries it, in tiles", 0, 2, p.lift)) return false;
        } else if (c.take("marks")) {
            if (!mark_of(c, "of", p.mark)) return false;
        } else if (mass && c.take("shape")) {
            if (!c.number("the shape of a mass (below 1 a star, 1 a diamond, 2 round, 4 and more a square)", 0.6, 10, p.shape)) return false;
        } else if (mass && c.take("flat")) {
            if (c.take("below")) {
                if (!c.number("how far below its middle a mass is cut flat, in shares of half its height", -0.8, 0.95, p.flat_below)) return false;
            } else if (c.take("above")) {
                if (!c.number("how far above its middle a mass is cut flat, in shares of half its height", -0.8, 0.95, p.flat_above)) return false;
            } else {
                c.why = "a mass is cut flat below B or flat above A";
                return false;
            }
        } else if (mass && c.take("hollow")) {
            if (!c.number("the share of a mass that is open in its middle", 0.1, 0.9, p.hollow)) return false;
        } else if (mass && c.take("open")) {
            bool side = false;
            for (int k = 0; k < kMassOpens && !side; ++k)
                if (c.take(kOpenNames[k])) p.open = static_cast<MassOpen>(k), side = true;
            if (!side) {
                c.why = "a hollow mass is open below, above, left or right (without `open` it is a closed ring)";
                return false;
            }
            p.gap = 0.3;
            if (c.numeric() && !c.number("the share of its round over which a hollow mass is open (0: a closed ring)", 0, 0.9, p.gap)) return false;
            open = true;
        } else if (tiers && c.take("profile")) {
            bool profile = false;
            for (int k = 0; k < kTierProfiles && !profile; ++k)
                if (c.take(kProfileNames[k])) p.profile = static_cast<TierProfile>(k), profile = true;
            if (!profile) {
                c.why = "the profile of tiers is cone, column, lens, funnel or hourglass";
                return false;
            }
        } else if (tiers && c.take("spaced")) {
            if (!c.number("the share of each step up the stem that is bare between two tiers", 0, 0.9, p.spaced)) return false;
        } else if (tiers && c.take("plates")) {
            p.plates = true;
        } else if (p.kind == PlantPartKind::cap && form(kCapForms, 6)) {
        } else if (p.kind == PlantPartKind::shelf && form(kShelfForms, 3)) {
        } else if (p.kind == PlantPartKind::pod && form(kPodForms, 4)) {
        } else if (p.kind == PlantPartKind::tube && form(kTubeForms, 2)) {
        } else if (p.kind == PlantPartKind::spike && form(kSpikeForms, 3)) {
        } else if (p.kind == PlantPartKind::spike && c.take("faces")) {
            if (!c.whole("the faces of a spike", 3, 8, p.faces)) return false;
        } else if (p.kind == PlantPartKind::orb && c.take("rays")) {
            if (!c.whole("the threads of an orb", 3, 64, p.rays)) return false;
        } else if (c.take("hangs")) {
            p.hangs = true;
        } else {
            c.why = "'" + std::string(c.peek()) + "' is not something " + (mass ? "a mass" : (tiers ? std::string("tiers") : "a " + kind)) + " can say (" + kind + " ... " + kind_options(p.kind) + ")";
            return false;
        }
    }
    if (!wide || (mass && !tall)) {
        c.why = mass ? "a mass says how wide and how tall it is: wide W tall H, in tiles" : (tiers ? "tiers say how wide the widest is: wide W, in tiles" : "a " + kind + " says how wide it is: wide W, in tiles");
        return false;
    }
    if (open && p.hollow == 0) {
        c.why = std::string("open ") + kOpenNames[static_cast<int>(p.open)] + " says where a hollow mass is open, and this mass is not hollow (hollow K)";
        return false;
    }
    if (!last_colour(c, mass ? "a mass" : (tiers ? std::string("tiers") : "a " + kind), p.role)) return false;
    if (static_cast<int>(r.bears.size()) >= kPlantLines) {
        c.why = "a plant bears six parts at most";
        static_assert(kPlantLines == 6, "the refusal says six");
        return false;
    }
    r.bears.push_back(p);
    return true;
}

const char* const kStemForm = "stem girth G [taper T] [swell AT BY] [joints N] [beads N [spindles] | drums N [by K] | waist K | club K]";

bool stem_line(Cursor& c, PlantRecord& r) {
    r.girth = 0.14, r.taper = 0.3, r.swell_at = r.swell_by = 0, r.joints = 0;
    r.run = StemRun::smooth, r.run_n = 0, r.run_by = 0, r.spindles = false;
    bool girth = false;
    const auto one_run = [&](StemRun run) {
        if (r.run != StemRun::smooth) {
            c.why = "a stem runs one way beyond its taper: beads, drums, a waist or a club";
            return false;
        }
        r.run = run;
        return true;
    };
    while (!c.done()) {
        if (c.take("girth")) {
            if (!c.number("the girth of a stem at its foot, in tiles", 0.02, 2, r.girth)) return false;
            girth = true;
        } else if (c.take("taper")) {
            if (!c.number("how much of its girth a stem has lost at its top", 0, 0.95, r.taper)) return false;
        } else if (c.take("swell")) {
            if (!c.number("where up the stem it swells, in shares of its height", 0, 1, r.swell_at) || !c.number("how much wider a stem is where it swells", 0.05, 4, r.swell_by)) return false;
        } else if (c.take("joints")) {
            if (!c.whole("the joints of a stem", 1, 24, r.joints)) return false;
        } else if (c.take("beads")) {
            if (!one_run(StemRun::beads) || !c.whole("the beads of a stem", 2, 24, r.run_n)) return false;
            if (c.take("spindles")) r.spindles = true;
        } else if (c.take("drums")) {
            if (!one_run(StemRun::drums) || !c.whole("the drums of a stem", 2, 16, r.run_n)) return false;
            r.run_by = 0.85;
            if (c.take("by") && !c.number("how many times as wide each next drum is", 0.5, 1.5, r.run_by)) return false;
        } else if (c.take("waist")) {
            if (!one_run(StemRun::waist) || !c.number("how narrow the waist of a stem is, in shares of its girth", 0.1, 0.95, r.run_by)) return false;
        } else if (c.take("club")) {
            if (!one_run(StemRun::club) || !c.number("how many times as thick a club is at its top", 1.1, 5, r.run_by)) return false;
        } else return c.end(kStemForm);
    }
    if (!girth) c.why = std::string("a stem says its girth: ") + kStemForm;
    return girth;
}

const char* const kFootForm = "foot plain | flared [K] | fins N [tall H] | stilts N [from F] | bulb [K] | mound [K] | floats GAP; then [of COLOUR]";

bool foot_line(Cursor& c, PlantRecord& r) {
    r.foot = FootKind::plain, r.foot_n = 0, r.foot_by = 0, r.foot_role_set = false, r.foot_role = PlantRole::bark;
    bool known = false;
    for (int k = 0; k < kFootKinds && !known; ++k)
        if (c.take(kFootNames[k])) r.foot = static_cast<FootKind>(k), known = true;
    if (!known) {
        c.why = c.done() ? std::string("foot says how the plant stands: ") + kFootForm : "'" + std::string(c.peek()) + "' is not a foot (" + kFootForm + ")";
        return false;
    }
    switch (r.foot) {
        case FootKind::flared:
            r.foot_by = 0.8;
            if (c.numeric() && !c.number("how much wider a flared foot is at the ground, in shares of the girth", 0.2, 3, r.foot_by)) return false;
            break;
        case FootKind::fins:
            if (!c.whole("the fins of a foot", 2, 12, r.foot_n)) return false;
            if (c.take("tall") && !c.number("how tall the fins of a foot are, in tiles", 0.05, 2, r.foot_by)) return false;
            break;
        case FootKind::stilts:
            r.foot_by = 0.3;
            if (!c.whole("the stilts of a foot", 2, 16, r.foot_n)) return false;
            if (c.take("from") && !c.number("from which share of the stem's height the stilts run to the ground", 0.05, 0.9, r.foot_by)) return false;
            break;
        case FootKind::bulb:
            r.foot_by = 2.4;
            if (c.numeric() && !c.number("how many times as wide as the girth a bulb is", 1.2, 6, r.foot_by)) return false;
            break;
        case FootKind::mound:
            if (c.numeric() && !c.number("how wide a mound is, in tiles", 0.1, 3, r.foot_by)) return false;
            break;
        case FootKind::floats:
            if (!c.number("how far over the ground the plant floats, in tiles", 0.02, 2, r.foot_by)) return false;
            break;
        default: break;
    }
    if (c.take("of")) {
        r.foot_role_set = true;
        return colour_of(c, "a foot", std::string_view(), r.foot_role) && c.end(kFootForm);
    }
    return c.end(kFootForm);
}

std::string foot_text(const PlantRecord& r) {
    const auto num = [](double v) { return number_text(v); };
    std::string t = kFootNames[static_cast<int>(r.foot)];
    switch (r.foot) {
        case FootKind::flared:
            if (r.foot_by != 0.8) t += " " + num(r.foot_by);
            break;
        case FootKind::fins: t += " " + std::to_string(r.foot_n) + (r.foot_by != 0 ? " tall " + num(r.foot_by) : std::string()); break;
        case FootKind::stilts: t += " " + std::to_string(r.foot_n) + (r.foot_by != 0.3 ? " from " + num(r.foot_by) : std::string()); break;
        case FootKind::bulb:
            if (r.foot_by != 2.4) t += " " + num(r.foot_by);
            break;
        case FootKind::mound:
            if (r.foot_by != 0) t += " " + num(r.foot_by);
            break;
        case FootKind::floats: t += " " + num(r.foot_by); break;
        default: break;
    }
    if (r.foot_role_set) t += std::string(" of ") + kRoleNames[static_cast<int>(r.foot_role)];
    return t;
}

bool say(flora_detail::PlantLines& state, const std::string& what, int line, std::string& why) {
    const auto [it, fresh] = state.said.emplace(what, line);
    if (!fresh) why = "this plant says " + what + " twice (lines " + std::to_string(it->second) + " and " + std::to_string(line) + ")";
    return fresh;
}

}  // namespace

const char* course_name(StemCourse c) { return kCourseNames[static_cast<int>(c)]; }
const char* arms_name(Arms a) { return kArmNames[static_cast<int>(a)]; }
const char* attitude_name(Attitude a) { return kAttitudeNames[static_cast<int>(a)]; }
const char* where_name(PlantPartWhere w) { return kWhereNames[static_cast<int>(w)]; }
const char* part_kind_name(PlantPartKind k) { return kKindNames[static_cast<int>(k)]; }
const char* profile_name(TierProfile p) { return kProfileNames[static_cast<int>(p)]; }
const char* open_name(MassOpen o) { return kOpenNames[static_cast<int>(o)]; }
const char* role_name(PlantRole r) { return kRoleNames[static_cast<int>(r)]; }
const char* section_name(Section s) { return kSectionNames[static_cast<int>(s)]; }
const char* run_name(StemRun r) { return kRunNames[static_cast<int>(r)]; }
const char* top_name(StemTop t) { return kTopNames[static_cast<int>(t)]; }
const char* foot_name(FootKind f) { return kFootNames[static_cast<int>(f)]; }
const char* mark_name(MarkKind m) { return kMarkNames[static_cast<int>(m)]; }

int part_forms(PlantPartKind k) {
    switch (k) {
        case PlantPartKind::cap: return 6;
        case PlantPartKind::shelf: return 3;
        case PlantPartKind::pod: return 4;
        case PlantPartKind::tube: return 2;
        case PlantPartKind::spike: return 3;
        default: return 1;
    }
}

const char* part_form_name(PlantPartKind k, int form) {
    if (form < 0 || form >= part_forms(k)) return nullptr;
    switch (k) {
        case PlantPartKind::cap: return kCapForms[form];
        case PlantPartKind::shelf: return kShelfForms[form];
        case PlantPartKind::pod: return kPodForms[form];
        case PlantPartKind::tube: return kTubeForms[form];
        case PlantPartKind::spike: return kSpikeForms[form];
        default: return "";
    }
}

namespace flora_detail {

bool plant_line(PlantRecord& r, PlantLines& state, int line, std::string_view text, std::string& why) {
    const std::vector<std::string_view> w = words_of(text);
    if (w.empty()) return true;
    const std::string_view key = w[0];
    Cursor c{w, why};
    if (key == "note") {
        if (!say(state, "its note", line, why)) return false;
        r.note = std::string(trimmed(text.substr(text.find("note") + 4)));
        return true;
    }
    if (key == "habit") {
        if (!say(state, "its habit", line, why)) return false;
        if (c.take("tree")) r.habit = PlantHabit::tree;
        else if (c.take("shrub")) r.habit = PlantHabit::shrub;
        else {
            why = "habit tree, or habit shrub: whether it stands among the trees or among the bushes";
            return false;
        }
        return c.end("habit tree | habit shrub");
    }
    if (key == "height") {
        if (!say(state, "its height", line, why)) return false;
        if (!c.number("the height of a stem, in tiles (0: no stem)", 0, 3.2, r.height_lo)) return false;
        r.height_hi = r.height_lo;
        if (!c.done() && !c.number("the height of the tallest, in tiles", r.height_lo, 3.2, r.height_hi)) return false;
        return c.end("height LO [HI]");
    }
    if (key == "stems") {
        if (!say(state, "its stems", line, why)) return false;
        r.spread = 0;
        if (!c.whole("the stems from one foot", 1, 9, r.stems_lo)) return false;
        r.stems_hi = r.stems_lo;
        if (c.numeric() && !c.whole("the stems from one foot, at most", r.stems_lo, 9, r.stems_hi)) return false;
        if (c.take("spread") && !c.number("how far the tops of the stems stand from the middle, in tiles", 0, 2, r.spread)) return false;
        return c.end("stems N [M] [spread S]");
    }
    if (key == "stem") return say(state, "its stem", line, why) && stem_line(c, r);
    if (key == "section") return say(state, "its section", line, why) && section_of(c, r.section, true) && c.end(kSectionForm);
    if (key == "top") {
        if (!say(state, "its top", line, why)) return false;
        bool known = false;
        for (int k = 0; k < kStemTops && !known; ++k)
            if (c.take(kTopNames[k])) r.top = static_cast<StemTop>(k), known = true;
        if (!known) {
            why = "top point, top round, top flat or top open: how a stem ends";
            return false;
        }
        return c.end("top point | round | flat | open");
    }
    if (key == "foot") return say(state, "its foot", line, why) && foot_line(c, r);
    if (key == "course") return say(state, "its course", line, why) && course_line(c, r);
    if (key == "arms") return say(state, "its arms", line, why) && arms_line(c, r);
    if (key == "order") {
        if (!say(state, "its order", line, why)) return false;
        return c.number("the order of its growth (1 strict, 0 wild)", 0, 1, r.order) && c.end("order K");
    }
    if (key == "bears") return bears_line(c, r, state);
    if (key == "fruit") {
        if (!say(state, "its fruit", line, why)) return false;
        r.fruit = r.fruit_on = 0;
        r.fruit_role = PlantRole::fruit;
        if (c.take("none")) return c.end("fruit none");
        if (!c.whole("how many fruit a plant bears", 1, 24, r.fruit)) return false;
        r.fruit_on = 2;
        if (c.take("on") && !c.whole("how many of eight individuals bear fruit", 1, 8, r.fruit_on)) return false;
        if (!c.take("of")) {
            why = "fruit says its colour last: fruit 5 on 2 of fruit (or of any colour: " + all_roles() + ")";
            return false;
        }
        return colour_of(c, "fruit", std::string_view(), r.fruit_role);
    }
    if (key == "bark") {
        if (!say(state, "its bark", line, why)) return false;
        if (c.take("streaks")) r.bark_streaks = true;
        else if (c.take("plain")) r.bark_streaks = false;
        else {
            why = "bark streaks of COLOUR, or bark plain of COLOUR (the colour of its body: " + all_roles() + ")";
            return false;
        }
        if (!c.take("of")) {
            why = "bark says its colour last: bark streaks of bark (or of any colour: " + all_roles() + ")";
            return false;
        }
        return colour_of(c, "bark", std::string_view(), r.bark);
    }
    if (key == "marks") {
        if (!say(state, "its marks", line, why)) return false;
        if (c.take("none")) {
            r.mark = PlantMark{};
            return c.end(kMarksForm);
        }
        return mark_of(c, std::string_view(), r.mark) && c.end(kMarksForm);
    }
    if (key == "on") return say(state, "where it stands", line, why) && grounds_of(c, "on", false, r.on);
    if (key == "thick") return say(state, "where it stands thick", line, why) && grounds_of(c, "thick", true, r.thick);
    if (key == "plenty") {
        if (!say(state, "how many there are of it", line, why)) return false;
        if (!c.whole("how many of a thousand candidates become one of it", 0, 1000, r.plenty_top)) return false;
        r.plenty_side = std::min(1000, r.plenty_top * 7 / 5);
        if (!c.done() && !c.whole("how many of a thousand candidates become one of it in the side view", 0, 1000, r.plenty_side)) return false;
        return c.end("plenty TOP [SIDE]");
    }
    if (key == "drifts") {
        if (!say(state, "where its drifts end", line, why)) return false;
        if (!c.whole("the value of its field of drifts below which there is none of it", 0, 1024, r.drifts_top)) return false;
        r.drifts_side = std::max(0, r.drifts_top - 120);
        if (!c.done() && !c.whole("the same in the side view", 0, 1024, r.drifts_side)) return false;
        return c.end("drifts TOP [SIDE]");
    }
    why = "'" + std::string(key) + "' is not something a plant says (" + kPlantKeys + ")";
    return false;
}

std::string plant_list() {
    std::string s;
    for (const PlantRecord& p : builtin_plants()) s += (s.empty() ? "" : ", ") + p.name;
    return s;
}

bool carried(const PlantRecord& r) {
    if (generator_name(r.name)) return false;
    for (const PlantRecord& p : builtin_plants())
        if (p.name == r.name) return false;
    return true;
}

}  // namespace flora_detail

// --------------------------------------------------------------- writing --

std::string write_record(const PlantRecord& r) {
    const auto num = [](double v) { return number_text(v); };
    const auto range = [](int lo, int hi) { return std::to_string(lo) + (hi != lo ? " " + std::to_string(hi) : ""); };
    std::string s = "define plant " + r.name + "\n";
    if (!r.note.empty()) s += "note " + r.note + "\n";
    s += std::string("habit ") + (r.habit == PlantHabit::tree ? "tree" : "shrub") + "\n";
    s += "height " + num(r.height_lo) + (r.height_hi != r.height_lo ? " " + num(r.height_hi) : "") + "\n";
    s += "stems " + range(r.stems_lo, r.stems_hi) + (r.spread != 0 ? " spread " + num(r.spread) : "") + "\n";
    s += "stem girth " + num(r.girth) + " taper " + num(r.taper);
    if (r.swell_by != 0) s += " swell " + num(r.swell_at) + " " + num(r.swell_by);
    if (r.joints != 0) s += " joints " + std::to_string(r.joints);
    switch (r.run) {
        case StemRun::beads: s += " beads " + std::to_string(r.run_n) + (r.spindles ? " spindles" : ""); break;
        case StemRun::drums: s += " drums " + std::to_string(r.run_n) + (r.run_by != 0.85 ? " by " + num(r.run_by) : std::string()); break;
        case StemRun::waist: s += " waist " + num(r.run_by); break;
        case StemRun::club: s += " club " + num(r.run_by); break;
        default: break;
    }
    s += "\n";
    // (one setting to a line; a line that says what it would say if it were left out is left out)
    if (r.section != BodySection{}) s += "section " + section_text(r.section) + "\n";
    if (r.top != StemTop::point) s += std::string("top ") + top_name(r.top) + "\n";
    if (r.foot != FootKind::plain || r.foot_role_set) s += "foot " + foot_text(r) + "\n";
    s += "course " + std::string(course_name(r.course));
    if (r.course != StemCourse::straight) s += " " + num(r.course_by);
    if (r.course == StemCourse::wavy || r.course == StemCourse::zigzag) s += " bends " + std::to_string(r.course_n);
    if (r.course == StemCourse::spiral) s += " turns " + std::to_string(r.course_n);
    s += "\narms " + std::string(arms_name(r.arms));
    const auto attitude = [&] {
        std::string a = std::string(" ") + attitude_name(r.attitude);
        if (r.attitude == Attitude::rise || r.attitude == Attitude::droop) a += " " + num(r.attitude_by);
        if (r.attitude == Attitude::droop && r.crest != 0.4) a += " crest " + num(r.crest);
        if (r.attitude == Attitude::square) a += " up " + num(r.attitude_by);
        return a;
    };
    const std::string arm_section = r.arm_section != BodySection{} ? " section " + section_text(r.arm_section) : std::string();
    switch (r.arms) {
        case Arms::none: break;
        case Arms::top: s += " " + range(r.arms_lo, r.arms_hi) + " long " + num(r.arm_long) + attitude() + arm_section; break;
        case Arms::whorls:
            s += " " + range(r.whorls_lo, r.whorls_hi) + " of " + range(r.arms_lo, r.arms_hi) + " long " + num(r.arm_long) + " from " + num(r.arm_from) + " shrink " + num(r.arm_shrink) + attitude() + arm_section;
            break;
        case Arms::alternate: s += " " + range(r.arms_lo, r.arms_hi) + " long " + num(r.arm_long) + " from " + num(r.arm_from) + " shrink " + num(r.arm_shrink) + attitude() + arm_section; break;
        case Arms::fork: s += " " + std::to_string(r.arms_lo) + " long " + num(r.arm_long) + " angle " + num(r.arm_angle) + " shrink " + num(r.arm_shrink) + arm_section; break;
        case Arms::wild: s += " long " + num(r.arm_long) + " wide " + num(r.arm_wide); break;
    }
    s += "\n";
    if (r.order != 1) s += "order " + num(r.order) + "\n";
    for (const PlantPart& p : r.bears) {
        const bool mass = p.kind == PlantPartKind::mass, tiers = p.kind == PlantPartKind::tiers;
        s += std::string("bears ") + part_kind_name(p.kind) + " " + where_name(p.where);
        // (how many: tiers always say it; a mass and the other kinds where they must, or where it is not one)
        const bool must = p.where == PlantPartWhere::along_arms || p.where == PlantPartWhere::around_stem || p.where == PlantPartWhere::foot;
        if (tiers || must || p.count != 1 || p.count_hi != 1) s += " " + range(p.count, p.count_hi);
        if (p.where == PlantPartWhere::around_stem) s += " from " + num(p.from);
        s += " wide " + num(p.wide);
        if (mass || p.tall != 0) s += std::string(p.kind == PlantPartKind::spike ? " long " : " tall ") + num(p.tall);
        if (!tiers && p.deep != 0) s += " deep " + num(p.deep);
        if (mass) {
            if (p.shape != 2) s += " shape " + num(p.shape);
            if (p.flat_below != 1) s += " flat below " + num(p.flat_below);
            if (p.flat_above != 1) s += " flat above " + num(p.flat_above);
            if (p.hollow != 0) s += " hollow " + num(p.hollow) + (p.gap != 0 ? std::string(" open ") + open_name(p.open) + " " + num(p.gap) : std::string());
        } else if (tiers) {
            if (p.profile != TierProfile::cone) s += std::string(" profile ") + profile_name(p.profile);
            if (p.spaced != 0) s += " spaced " + num(p.spaced);
            if (p.plates) s += " plates";
        } else {
            if (part_forms(p.kind) > 1) s += std::string(" ") + part_form_name(p.kind, p.form);
            if (p.faces != 0) s += " faces " + std::to_string(p.faces);
            if (p.rays != 0) s += " rays " + std::to_string(p.rays);
            if (p.hangs) s += " hangs";
        }
        if (!tiers && p.shrink != 1) s += " shrink " + num(p.shrink);
        if (p.lift != 0) s += " float " + num(p.lift);
        if (p.mark.kind != MarkKind::none) s += " marks " + mark_text(p.mark);
        s += std::string(" of ") + role_name(p.role) + "\n";
    }
    if (r.fruit) s += "fruit " + std::to_string(r.fruit) + " on " + std::to_string(r.fruit_on) + " of " + role_name(r.fruit_role) + "\n";
    s += std::string("bark ") + (r.bark_streaks ? "streaks" : "plain") + " of " + role_name(r.bark) + "\n";
    if (r.mark.kind != MarkKind::none) s += "marks " + mark_text(r.mark) + "\n";
    s += "on " + r.on + "\n";
    s += "thick " + grounds_text(r.thick) + "\n";
    s += "plenty " + std::to_string(r.plenty_top) + " " + std::to_string(r.plenty_side) + "\n";
    s += "drifts " + std::to_string(r.drifts_top) + " " + std::to_string(r.drifts_side) + "\n";
    return s + "end\n";
}

// ------------------------------------------------------------ soundness --

std::string plant_fault(const PlantRecord& r) {
    // Nothing is refused for how it looks. What cannot be drawn is refused: more parts than a picture holds, a
    // plant larger than the largest there may be.
    const detail::PlantReach reach = detail::plant_reach(r);
    if (reach.parts > kPlantParts || reach.limbs > 4000)
        return "it would bear " + std::to_string(reach.parts) + " parts on " + std::to_string(reach.limbs) + " limbs: a plant has " + std::to_string(kPlantParts) + " parts at most, on 4000 limbs";
    if (reach.tall > kPlantTall) return "its picture would be " + number_text(std::ceil(reach.tall * 100) / 100) + " tiles tall: a plant is " + number_text(kPlantTall) + " tiles tall at most";
    if (reach.wide > kPlantWide) return "its picture would be " + number_text(std::ceil(reach.wide * 100) / 100) + " tiles wide: a plant is " + number_text(kPlantWide) + " tiles wide at most";
    return "";
}

// ------------------------------------------------------- the built-in ones --

namespace {

// The built-in text: plants alone, each `like` a species before it.
bool read_plants(std::string_view text, std::vector<PlantRecord>& out, std::string& error) {
    PlantRecord r;
    flora_detail::PlantLines state;
    bool open = false;
    int number = 0, start = 0, own = 0;
    const auto fail = [&](int line, const std::string& why) {
        error = "line " + std::to_string(line) + ": " + why;
        return false;
    };
    for (std::size_t pos = 0; pos <= text.size();) {
        std::size_t end = text.find('\n', pos);
        if (end == std::string_view::npos) end = text.size();
        ++number;
        const std::string_view line = trimmed(text.substr(pos, end - pos));
        pos = end + 1;
        if (line.empty() || line[0] == '#') continue;
        const std::vector<std::string_view> w = words_of(line);
        if (w[0] == "define") {
            if (open || w.size() < 3 || w[1] != "plant") return fail(number, "the built-in species are plants, one after another");
            r = PlantRecord{};
            r.name = std::string(trimmed(line.substr(line.find("plant") + 5)));
            state = {};
            open = true, start = number, own = 0;
        } else if (!open) {
            return fail(number, "outside a record");
        } else if (w[0] == "end") {
            const std::string fault = plant_fault(r);
            if (!fault.empty()) return fail(start, "the plant '" + r.name + "': " + fault);
            out.push_back(r);
            open = false;
        } else if (w[0] == "like") {
            const std::string_view name = trimmed(line.substr(4));
            const PlantRecord* from = nullptr;
            for (const PlantRecord& p : out)
                if (p.name == name) from = &p;
            if (!from || own > 0) return fail(number, "like " + std::string(name));
            const std::string me = r.name;
            r = *from;
            r.name = me;
            ++own;
        } else {
            std::string why;
            if (!flora_detail::plant_line(r, state, number, line, why)) return fail(number, why);
            ++own;
        }
    }
    return !open || fail(start, "no end");
}

}  // namespace

const std::vector<PlantRecord>& builtin_plants() {
    static const std::vector<PlantRecord> all = [] {
        std::vector<PlantRecord> out;
        std::string error;
        if (!read_plants(flora_text(), out, error)) {
            std::fprintf(stderr, "spritegen: the built-in plants do not read: %s\n", error.c_str());
            std::abort();
        }
        return out;
    }();
    return all;
}

const std::vector<std::string>& known_plants() {
    static const std::vector<std::string> four = {"tree", "pine", "bare tree", "bush"};
    return four;
}

const PlantRecord* Records::plant(std::string_view name) const {
    for (const PlantRecord& r : plants)
        if (r.name == name) return &r;
    return nullptr;
}

const PlantRecord* find_plant_record(std::string_view name, const Records* own) {
    if (own)
        if (const PlantRecord* r = own->plant(name)) return r;
    uint64_t seed = 0;
    if (name != "generated" && generated_seed(name, 0, seed)) return &generated_plant(seed);
    for (const PlantRecord& r : builtin_plants())
        if (r.name == name) return &r;
    return nullptr;
}

std::vector<FloraEntry> flora_of(const Tint& tint) {
    const BiomeRecord& biome = biome_record(tint.biome);
    std::vector<FloraEntry> out;
    for (const Grows& g : biome.grows) {
        const PlantRecord* p = nullptr;
        for (const PlantRecord& own : biome.plants)
            if (own.name == g.plant) p = &own;
        if (!p) p = find_plant_record(g.plant);
        if (p && g.share > 0) out.push_back({*p, g.share});
    }
    if (out.empty())
        for (const std::string& name : known_plants())
            if (const PlantRecord* p = find_plant_record(name)) out.push_back({*p, 1.0});
    return out;
}

}  // namespace spritegen::tiles
