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
const char* const kWhereNames[4] = {"at top", "at tips", "along arms", "around stem"};
const char* const kProfileNames[kTierProfiles] = {"cone", "column", "lens", "funnel", "hourglass"};
const char* const kOpenNames[kMassOpens] = {"below", "above", "left", "right"};
const char* const kRoleNames[kPlantRoles] = {"leaf", "needle", "bark", "pine bark", "pale bark", "fruit", "white", "yellow", "pink", "violet", "red"};
// (the grounds of the top-down view on which a plant may stand)
const char* const kGrounds[] = {"grass", "forest", "dirt", "sand", "cracked", "snow"};

const char* const kPlantKeys = "note, like, habit, height, stems, stem, course, arms, order, bears, fruit, bark, on, thick, plenty, drifts, end";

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

bool role_of(Cursor& c, const std::string& what, std::initializer_list<PlantRole> allowed, PlantRole& out) {
    std::string name;
    for (std::size_t k = c.at; k < c.w.size(); ++k) name += (name.empty() ? "" : " ") + std::string(c.w[k]);
    std::string list;
    for (const PlantRole r : allowed) list += (list.empty() ? "" : ", ") + std::string(kRoleNames[static_cast<int>(r)]);
    for (const PlantRole r : allowed)
        if (name == kRoleNames[static_cast<int>(r)]) {
            out = r;
            c.at = c.w.size();
            return true;
        }
    c.why = name.empty() ? what + " says its colours last: of " + list : "'" + name + "' is not a colour for " + what + " (there are: " + list + ")";
    return false;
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
    "[shrink K] | wild long L wide W; HOW: rise DEGREES, level, droop D [crest C], square [up U]";

bool arms_line(Cursor& c, PlantRecord& r) {
    r.arms = Arms::none;
    r.arms_lo = r.arms_hi = r.whorls_lo = r.whorls_hi = 0;
    r.arm_long = 0, r.arm_from = 0.4, r.arm_shrink = 1, r.arm_angle = 0, r.arm_wide = 0;
    r.attitude = Attitude::level;
    r.attitude_by = 0;
    r.crest = 0.4;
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
        return range("the arms of a wheel", 1, 16, r.arms_lo, r.arms_hi) && longs() && attitude_of(c, r) && c.end(kArmsForm);
    }
    if (c.take("whorls")) {
        r.arms = Arms::whorls;
        if (!range("the whorls", 1, 8, r.whorls_lo, r.whorls_hi)) return false;
        if (!c.take("of")) {
            c.why = "whorls say how many arms each has: whorls 3 of 5 long 0.5";
            return false;
        }
        return range("the arms of a whorl", 1, 12, r.arms_lo, r.arms_hi) && longs() && up_the_stem() && c.end(kArmsForm);
    }
    if (c.take("alternate")) {
        r.arms = Arms::alternate;
        return range("alternate arms", 1, 16, r.arms_lo, r.arms_hi) && longs() && up_the_stem() && c.end(kArmsForm);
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
        return c.end(kArmsForm);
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
    "bears mass WHERE wide W tall H [deep D] [shape S] [flat below B] [flat above A] [hollow K [open SIDE [G]]] [shrink K] of COLOUR | bears tiers WHERE wide W [tall H] [profile P] [spaced G] "
    "[plates] of COLOUR | bears nothing; WHERE: at top, at tips, along arms N, around stem N [from F] (tiers: at top [N [M]], at tips [N [M]], along arms N [M], around stem N [M] [from F])";

bool bears_line(Cursor& c, PlantRecord& r, flora_detail::PlantLines& state) {
    if (!state.bears) r.bears.clear();  // (what `like` brought goes with the first line of its own)
    state.bears = true;
    if (c.take("nothing")) {
        r.bears.clear();
        return c.end(kBearsForm);
    }
    PlantPart p;
    if (c.take("mass")) p.kind = PlantPartKind::mass;
    else if (c.take("tiers")) p.kind = PlantPartKind::tiers;
    else {
        c.why = c.done() ? std::string("bears says a part: ") + kBearsForm : "'" + std::string(c.peek()) + "' is not a part a plant bears (mass, tiers; " + kBearsForm + ")";
        return false;
    }
    const bool mass = p.kind == PlantPartKind::mass;
    if (!mass) p.tall = 0, p.count = p.count_hi = 3;
    // how many tiers to a stack, from N on the small individuals to M on the large
    const auto stack = [&](bool wanted) {
        if (!wanted && !c.numeric()) return true;
        if (!c.whole("how many tiers there are to a stack", 1, 12, p.count)) return false;
        p.count_hi = p.count;
        return !c.numeric() || c.whole("how many tiers there are to a stack, at most", p.count, 12, p.count_hi);
    };
    // where
    const char* const places = "a part sits at top, at tips, along arms N or around stem N";
    if (c.take("at")) {
        if (c.take("top")) p.where = PlantPartWhere::top;
        else if (c.take("tips")) p.where = PlantPartWhere::tips;
        else {
            c.why = places;
            return false;
        }
        if (!mass && !stack(false)) return false;
    } else if (c.take("along")) {
        if (!c.take("arms")) {
            c.why = places;
            return false;
        }
        p.where = PlantPartWhere::along_arms;
        if (mass) {
            if (!c.whole("how many masses sit along an arm", 1, 8, p.count)) return false;
            p.count_hi = p.count;
        } else if (!stack(true)) return false;
    } else if (c.take("around")) {
        if (!c.take("stem")) {
            c.why = places;
            return false;
        }
        p.where = PlantPartWhere::around_stem;
        if (mass) {
            if (!c.whole("how many masses sit around a stem", 1, 12, p.count)) return false;
            p.count_hi = p.count;
        } else if (!stack(true)) return false;
        p.from = mass ? 0.4 : 0.12;
        if (c.take("from") && !c.number("from which share of the stem's height the part sits", 0, 0.95, p.from)) return false;
    } else {
        c.why = "a part says where it sits: at top, at tips, along arms N or around stem N (" + std::string(kBearsForm) + ")";
        return false;
    }
    bool wide = false, tall = false, open = false;
    while (!c.done() && c.peek() != "of") {
        if (c.take("wide")) {
            if (!c.number(mass ? "how wide a mass is, in tiles" : "how wide the widest tier is, in tiles", 0.05, 3, p.wide)) return false;
            wide = true;
        } else if (c.take("tall")) {
            if (!c.number(mass ? "how tall a mass is, in tiles" : "how tall a stack of tiers over a top or a tip stands (one tier on an arm is), in tiles", 0.05, 3, p.tall)) return false;
            tall = true;
        } else if (mass && c.take("deep")) {
            if (!c.number("how deep a mass is, in tiles", 0.05, 3, p.deep)) return false;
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
            bool known = false;
            for (int k = 0; k < kMassOpens && !known; ++k)
                if (c.take(kOpenNames[k])) p.open = static_cast<MassOpen>(k), known = true;
            if (!known) {
                c.why = "a hollow mass is open below, above, left or right (without `open` it is a closed ring)";
                return false;
            }
            p.gap = 0.3;
            if (c.numeric() && !c.number("the share of its round over which a hollow mass is open (0: a closed ring)", 0, 0.9, p.gap)) return false;
            open = true;
        } else if (mass && c.take("shrink")) {
            if (!c.number("how many times the size of the one before each next mass is", 0.3, 1.6, p.shrink)) return false;
        } else if (!mass && c.take("profile")) {
            bool known = false;
            for (int k = 0; k < kTierProfiles && !known; ++k)
                if (c.take(kProfileNames[k])) p.profile = static_cast<TierProfile>(k), known = true;
            if (!known) {
                c.why = "the profile of tiers is cone, column, lens, funnel or hourglass";
                return false;
            }
        } else if (!mass && c.take("spaced")) {
            if (!c.number("the share of each step up the stem that is bare between two tiers", 0, 0.9, p.spaced)) return false;
        } else if (!mass && c.take("plates")) {
            p.plates = true;
        } else {
            c.why = "'" + std::string(c.peek()) + "' is not something " + (mass ? "a mass" : "tiers") + " can say (" + kBearsForm + ")";
            return false;
        }
    }
    if (!wide || (mass && !tall)) {
        c.why = mass ? "a mass says how wide and how tall it is: wide W tall H, in tiles" : "tiers say how wide the widest is: wide W, in tiles";
        return false;
    }
    if (open && p.hollow == 0) {
        c.why = std::string("open ") + kOpenNames[static_cast<int>(p.open)] + " says where a hollow mass is open, and this mass is not hollow (hollow K)";
        return false;
    }
    if (!c.take("of")) {
        c.why = std::string(mass ? "a mass" : "tiers") + " says its colours last: of leaf, of needle, or of a flower's (white, yellow, pink, violet, red)";
        return false;
    }
    if (!role_of(c, mass ? "a mass" : "tiers", {PlantRole::leaf, PlantRole::needle, PlantRole::white, PlantRole::yellow, PlantRole::pink, PlantRole::violet, PlantRole::red}, p.role)) return false;
    if (r.bears.size() >= 3) {
        c.why = "a plant bears three parts at most";
        return false;
    }
    r.bears.push_back(p);
    return true;
}

bool stem_line(Cursor& c, PlantRecord& r) {
    r.girth = 0.14, r.taper = 0.3, r.swell_at = r.swell_by = 0, r.joints = 0;
    bool girth = false;
    const char* const form = "stem girth G [taper T] [swell AT BY] [joints N]";
    while (!c.done()) {
        if (c.take("girth")) {
            if (!c.number("the girth of a stem at its foot, in tiles", 0.02, 1.5, r.girth)) return false;
            girth = true;
        } else if (c.take("taper")) {
            if (!c.number("how much of its girth a stem has lost at its top", 0, 0.95, r.taper)) return false;
        } else if (c.take("swell")) {
            if (!c.number("where up the stem it swells, in shares of its height", 0, 1, r.swell_at) || !c.number("how much wider a stem is where it swells", 0.05, 4, r.swell_by)) return false;
        } else if (c.take("joints")) {
            if (!c.whole("the joints of a stem", 1, 24, r.joints)) return false;
        } else return c.end(form);
    }
    if (!girth) c.why = std::string("a stem says its girth: ") + form;
    return girth;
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
const char* profile_name(TierProfile p) { return kProfileNames[static_cast<int>(p)]; }
const char* open_name(MassOpen o) { return kOpenNames[static_cast<int>(o)]; }
const char* role_name(PlantRole r) { return kRoleNames[static_cast<int>(r)]; }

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
        if (!c.number("the height of a stem, in tiles", 0.05, 3.2, r.height_lo)) return false;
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
            why = "fruit says its colour last: fruit 5 on 2 of fruit (or of white, yellow, pink, violet, red)";
            return false;
        }
        return role_of(c, "fruit", {PlantRole::fruit, PlantRole::white, PlantRole::yellow, PlantRole::pink, PlantRole::violet, PlantRole::red}, r.fruit_role);
    }
    if (key == "bark") {
        if (!say(state, "its bark", line, why)) return false;
        if (c.take("streaks")) r.bark_streaks = true;
        else if (c.take("plain")) r.bark_streaks = false;
        else {
            why = "bark streaks of COLOUR, or bark plain of COLOUR (bark, pine bark, pale bark)";
            return false;
        }
        if (!c.take("of")) {
            why = "bark says its colour last: bark streaks of bark (or of pine bark, of pale bark)";
            return false;
        }
        return role_of(c, "bark", {PlantRole::bark, PlantRole::pine_bark, PlantRole::pale_bark}, r.bark);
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
    s += "\ncourse " + std::string(course_name(r.course));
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
    switch (r.arms) {
        case Arms::none: break;
        case Arms::top: s += " " + range(r.arms_lo, r.arms_hi) + " long " + num(r.arm_long) + attitude(); break;
        case Arms::whorls:
            s += " " + range(r.whorls_lo, r.whorls_hi) + " of " + range(r.arms_lo, r.arms_hi) + " long " + num(r.arm_long) + " from " + num(r.arm_from) + " shrink " + num(r.arm_shrink) + attitude();
            break;
        case Arms::alternate: s += " " + range(r.arms_lo, r.arms_hi) + " long " + num(r.arm_long) + " from " + num(r.arm_from) + " shrink " + num(r.arm_shrink) + attitude(); break;
        case Arms::fork: s += " " + std::to_string(r.arms_lo) + " long " + num(r.arm_long) + " angle " + num(r.arm_angle) + " shrink " + num(r.arm_shrink); break;
        case Arms::wild: s += " long " + num(r.arm_long) + " wide " + num(r.arm_wide); break;
    }
    s += "\n";
    if (r.order != 1) s += "order " + num(r.order) + "\n";
    for (const PlantPart& p : r.bears) {
        const bool mass = p.kind == PlantPartKind::mass;
        s += std::string("bears ") + (mass ? "mass " : "tiers ") + where_name(p.where);
        if (!mass) s += " " + range(p.count, p.count_hi);
        else if (p.where == PlantPartWhere::along_arms || p.where == PlantPartWhere::around_stem) s += " " + std::to_string(p.count);
        if (p.where == PlantPartWhere::around_stem) s += " from " + num(p.from);
        s += " wide " + num(p.wide);
        if (!mass && p.tall != 0) s += " tall " + num(p.tall);
        if (mass) {
            s += " tall " + num(p.tall);
            if (p.deep != 0) s += " deep " + num(p.deep);
            if (p.shape != 2) s += " shape " + num(p.shape);
            if (p.flat_below != 1) s += " flat below " + num(p.flat_below);
            if (p.flat_above != 1) s += " flat above " + num(p.flat_above);
            if (p.hollow != 0) s += " hollow " + num(p.hollow) + (p.gap != 0 ? std::string(" open ") + open_name(p.open) + " " + num(p.gap) : std::string());
            if (p.shrink != 1) s += " shrink " + num(p.shrink);
        } else {
            if (p.profile != TierProfile::cone) s += std::string(" profile ") + profile_name(p.profile);
            if (p.spaced != 0) s += " spaced " + num(p.spaced);
            if (p.plates) s += " plates";
        }
        s += std::string(" of ") + role_name(p.role) + "\n";
    }
    if (r.fruit) s += "fruit " + std::to_string(r.fruit) + " on " + std::to_string(r.fruit_on) + " of " + role_name(r.fruit_role) + "\n";
    s += std::string("bark ") + (r.bark_streaks ? "streaks" : "plain") + " of " + role_name(r.bark) + "\n";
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
