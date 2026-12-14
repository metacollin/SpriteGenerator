// Tile generator: what a craft makes (see craft.hpp): the catalogue of a
// craft for a seed, and the craft of a seed.
//
// A thing of a catalogue is drawn from its craft: a foot, bodies and a cap by
// the craft's weights, their sizes by how slender and how large the craft
// builds, their dress by its lines; then what its role asks for (a light
// glows, a marker shows a mark). The things of one role start from different
// kinds of part, so that they differ in build and not in size alone. Nothing
// is drawn again for how it looks: only the hard limits of thing_faults() are
// measured, and a thing that fails one is repaired (made smaller, set back on
// its axis) or, if that does not help, drawn again from a fork of the seed.
#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "spritegen/detmath.hpp"
#include "spritegen/rng.hpp"
#include "spritegen/tiles/archetypes.hpp"
#include "spritegen/tiles/craft.hpp"

namespace spritegen::tiles {

namespace {

// ----------------------------------------------------------- choosing --

double total(const Weights& w) {
    double s = 0;
    for (const auto& kv : w) s += kv.second;
    return s;
}

// One of the names, as often as its weight says.
std::string pick(FeatureRng& rng, const Weights& w) {
    const double at = rng.uniform() * total(w);
    double run = 0;
    for (const auto& [name, weight] : w) {
        run += weight;
        if (at < run) return name;
    }
    return w.empty() ? std::string() : w.back().first;
}

// The names in an order drawn by their weights, each once: the first is the most likely the heaviest.
std::vector<std::string> order_of(FeatureRng& rng, Weights w) {
    std::vector<std::string> out;
    while (!w.empty()) {
        const std::string name = pick(rng, w);
        out.push_back(name);
        w.erase(std::find_if(w.begin(), w.end(), [&](const auto& kv) { return kv.first == name; }));
    }
    return out;
}

Weights or_else(const Weights& w, std::initializer_list<std::pair<const char*, double>> fallback) {
    if (!w.empty()) return w;
    Weights out;
    for (const auto& [name, weight] : fallback) out.push_back({name, weight});
    return out;
}

double round2(double v) { return std::round(v * 100) / 100; }
double between(FeatureRng& rng, double lo, double hi) { return round2(rng.range(lo, hi)); }

ThingLine make(std::string word, std::string kind, std::string form = "", std::string of = "") {
    ThingLine l;
    l.word = std::move(word), l.kind = std::move(kind), l.of = std::move(of);
    if (const ThingLineInfo* info = find_thing_line(l.word, l.kind))
        if (!info->forms.empty() && form != info->forms[0]) l.form = std::move(form);
    return l;
}

// ------------------------------------------------------- what parts are --

// How wide a part is where the next stands on it, and how far apart its feet stand, in metres (as the builder has
// them, nearly: what is measured decides).
double top_width(const ThingLine& l) {
    const std::string& k = l.kind;
    const double w = l.number("wide");
    if (k == "turned") {
        const double belly = l.number("belly"), neck = l.number("neck"), lip = l.number("lip");
        if (belly >= (lip > 0 ? 0.88 : 1.0)) return w;
        return w * (neck + lip * (1 - neck));
    }
    if (k == "taper") return l.number("top");
    if (k == "cap") return 0;
    if (k == "legs") return l.form == "trestle" ? w : l.number("top");
    if (k == "ring") return 0.1;
    return w;
}

double foot_span(const ThingLine& l) {
    if (l.kind == "turned") return l.number("wide") * (l.number("belly") > 0 ? l.number("foot") : 1.0);
    if (l.kind == "ring") return 0.1;
    return l.number("wide");
}

bool stands_on_feet(const ThingLine& l) { return l.kind == "frame" || l.kind == "legs"; }

double height_of(const ThingLine& l) { return l.kind == "ring" ? l.number("wide") : l.number("tall"); }

// Does the top of a part carry feet that stand apart (legs, the posts of a frame), `span` metres from one to the
// other? (A plate that wide and that deep does.)
bool carries_feet(const ThingLine& l, double span) {
    const std::string& k = l.kind;
    if (k == "slab" || k == "drum" || k == "cage") return l.number("wide") + 0.02 >= span;
    if (k == "block") return l.number("wide") + 0.02 >= span && (l.number("deep") <= 0 || l.number("deep") + 0.02 >= span);
    // (what narrows to its top carries them with a pixel of the smallest tiles to spare)
    if (k == "turned" || k == "taper") return top_width(l) >= span + 0.08;
    return false;
}

bool round_part(const ThingLine& l) {
    const std::string& k = l.kind;
    return k == "drum" || k == "turned" || k == "cap" || (k == "slab" && l.form == "round") || (k == "taper" && l.form.empty()) || (k == "cage" && l.form.empty()) ||
           (k == "post" && l.form.empty());
}

// --------------------------------------------------------------- a thing --

// What a kind of part serves for (in the order of part_kinds(): block, slab, drum, turned, taper, cap, post, legs,
// cage, frame, ring, board, banner): any place in a stack; to hold something; a pillar; a pole; a bowl; a head on a
// pole; a stone among stones. A craft's weights of its kinds are multiplied by these, and a kind that the craft does
// not name serves a little, so that every role finds a part that suits it in every craft.
enum Purpose { kAny, kHolder, kPillar, kPole, kBowl, kHead, kStone, kPurposes };
const double kServes[kPurposes][13] = {
    {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1},
    {1, 0.1, 1, 1, 0.7, 0.25, 0.02, 0, 0.5, 0, 0.03, 0.02, 0.01},
    {1, 0.05, 1, 0.8, 1, 0.1, 0.3, 0, 0.3, 0, 0.05, 0.05, 0},
    {0.15, 0, 0.2, 0.25, 0.3, 0, 1, 0, 0, 0, 0, 0, 0},
    {0.3, 0.2, 1, 1, 0.8, 0, 0.03, 0, 0.3, 0, 0, 0, 0},
    {1, 0.3, 1, 1, 1, 1, 0, 0, 1, 0.2, 1, 0.5, 0.2},
    {1, 0.5, 0.7, 0.6, 1, 0.3, 0.6, 0.05, 0.1, 0.2, 0.3, 0.2, 0.05},
};

struct Part {
    ThingLine line;
    std::vector<ThingLine> dress;  // its dress, and the arms it holds out with what hangs from them
    bool body = false;             // a part that the craft dresses
};

std::string article(const std::string& word) { return (std::string("aeiou").find(word[0]) == std::string::npos ? "a " : "an ") + word; }

std::string part_word(const ThingLine& l) {
    if (l.kind == "cap") return l.form.empty() ? "dome" : l.form;
    if (l.kind == "taper") return l.form == "pyramid" ? (l.number("top") > l.number("wide") ? "hopper" : "tapering pier") : (l.number("top") > l.number("wide") ? "funnel" : "cone");
    if (l.kind == "turned") return "turned form";
    if (l.kind == "slab") return l.form == "round" ? "disc" : "slab";
    if (l.kind == "legs") return l.form == "trestle" ? "trestle" : "stand of legs";
    if (l.kind == "frame") return l.form == "arch" ? "arch" : "frame";
    return l.kind;
}

// Makes one thing of a catalogue: the k-th of its role.
class Maker {
public:
    Maker(const CraftRecord& craft, int role, int k, uint64_t seed, int attempt)
        : c(craft), role_(role), k_(k), roll_(FeatureRng(seed, salt("catalogue " + craft.name)).fork(static_cast<uint64_t>(role))),
          rng(roll_.fork(1000 + static_cast<uint64_t>(k) * 16 + static_cast<uint64_t>(attempt))) {
        materials_ = or_else(c.materials, {{"stone", 1}});
        r.name = c.name + " " + role_name(role) + " " + std::to_string(k + 1);
        r.role = role_name(role);
        r.paint = c.paint, r.trim = c.trim;
        // how large: its height and its width by its role, by how slender the craft builds and how large
        static const double kHigh[kThingRoles] = {0.75, 2.1, 1.5, 2.4}, kWide[kThingRoles] = {0.7, 0.5, 0.55, 0.8};
        const double vary = rng.range(0.75, 1.3);
        const double vary_w = rng.range(0.8, 1.2);
        const double grow = 0.6 + 0.8 * c.size;
        high = std::clamp(kHigh[role] * (0.6 + 0.9 * c.slender) * grow * vary, 0.25, 4.7);
        wide = std::clamp(kWide[role] * (1.25 - 0.95 * c.slender * std::sqrt(c.slender)) * grow * vary_w, 0.1, 0.98);
        // the orders of this role: the k-th thing takes the k-th build, kind of part, foot and cap of each
        FeatureRng order = roll_.fork(7);
        for (int p = 0; p < kPurposes; ++p) kinds_[p] = order_of(order, serving(static_cast<Purpose>(p)));
        feet_ = order_of(order, or_else(c.feet, {{"none", 1}}));
        caps_ = order_of(order, or_else(c.caps, {{"none", 1}}));
        const Weights builds = role == 0   ? or_else(c.containers, {{"jar", 3}, {"stand", 1}, {"pile", 1}, {"hung", 1}, {"tub", 1}})
                               : role == 1 ? or_else(c.lights, {{"fire", 1}, {"cage", 1}})
                               : role == 2 ? or_else(c.markers, {{"board", 1}, {"glyph", 1}})
                                           : or_else(c.monuments, {{"forms", 2}, {"spire", 1}, {"ring", 1}});
        builds_ = order_of(order, builds);
        // the parts of its stack
        const int span = c.stack_hi - c.stack_lo, count = kCatalogue[role];
        n = c.stack_lo + (span > 0 ? (k * span / std::max(1, count - 1) + rng.below(2)) % (span + 1) : 0);
        if (role == 3) n = std::min(9, n + rng.below(3));
        n = std::clamp(n, 1, 9);
        Weights arms = or_else(c.arms, {{"none", 1}});
        arm = pick(rng, arms);
        main_of = material();
        one_material = rng.chance(0.6);
        glow_ = pick(rng, or_else(c.glows, {{"lamp", 1}}));
        cell_ = 0.04 + 0.02 * rng.below(4);
        start_ = 1 + rng.below(63);
    }

    ObjectRecord thing() {
        if (role_ == 0) container();
        else if (role_ == 1) light();
        else if (role_ == 2) marker();
        else monument();
        if (role_ >= 2) open_top(c.hollow * 0.6);
        dress();
        glow_others();
        extras();
        off_axis();
        stand_feet();
        write();
        return r;
    }

private:
    const CraftRecord& c;
    int role_, k_;
    FeatureRng roll_;
    FeatureRng rng;
    ObjectRecord r;
    Weights materials_;
    std::vector<std::string> kinds_[kPurposes], feet_, caps_, builds_;
    std::vector<Part> parts;
    double high = 1, wide = 0.5, wmax = 0.98;
    int n = 2, members = 1;
    std::string layout, arm, main_of, glow_, said;
    bool one_material = true, has_arm = false, stiff = false;  // stiff: nothing of it steps aside, floats or leans
    double cell_ = 0.06;
    int start_ = 1;

    // ---- choosing
    std::string material() { return pick(rng, materials_); }
    // a material for what is laid on another: a paint, the trim, or a second material of the craft
    std::string accent(const std::string& on) {
        const int which = rng.below(4);
        if (which == 0) return "paint";
        if (which == 1) return "trim";
        const std::string m = material();
        return m == on ? "trim" : m;
    }
    // the craft's kinds of part as they serve a purpose
    Weights serving(Purpose p) const {
        const std::vector<const char*>& names = part_kinds();
        double sum = 0;
        for (const auto& kv : c.parts) sum += kv.second;
        const double mean = c.parts.empty() ? 1.0 : sum / static_cast<double>(c.parts.size());
        Weights out;
        for (std::size_t i = 0; i < names.size() && i < 13; ++i) {
            double w = c.parts.empty() ? 1.0 : (p == kAny ? 0.0 : 0.12 * mean);
            for (const auto& kv : c.parts)
                if (kv.first == names[i]) w = kv.second;
            w *= kServes[p][i];
            if (w > 0) out.push_back({names[i], w});
        }
        if (out.empty()) out.push_back({"block", 1});
        return out;
    }
    std::string kind(Purpose p) { return pick(rng, serving(p)); }
    template <class T>
    const T& nth(const std::vector<T>& of) const {
        return of[static_cast<std::size_t>(k_) % of.size()];
    }
    // shares of a height for so many parts: the first takes the most
    std::vector<double> shares(int count, double even = 0) {
        std::vector<double> out;
        double sum = 0;
        for (int i = 0; i < count; ++i) {
            const double s = rng.range(0.5, 1.5);
            out.push_back(even > 0 ? even + s : (i == 0 ? s + 1.0 : s));
            sum += out.back();
        }
        for (double& s : out) s /= sum;
        return out;
    }

    // ---- parts
    std::size_t push(const ThingLine& l, bool body = true) {
        parts.push_back(Part{l, {}, body});
        return parts.size() - 1;
    }

    // a part of that kind, `w` across at its widest and `t` high
    ThingLine body(const std::string& kd, double w, double t, const std::string& of) {
        ThingLine l = make("part", kd, "", of);
        const auto form = [&](std::initializer_list<const char*> forms) {
            const int count = static_cast<int>(forms.size()), which = rng.below(count);
            l = make("part", kd, *(forms.begin() + which), of);
        };
        w = round2(std::clamp(w, 0.04, 2.0)), t = round2(std::clamp(t, 0.04, 4.7));
        if (kd == "block") {
            const double deep = rng.range(0.5, 1.2);
            l.set("wide", w), l.set("tall", t);
            if (rng.chance(0.4)) l.set("deep", round2(std::clamp(w * deep, 0.04, 1.0)));
        } else if (kd == "slab") {
            form({"square", "round"});
            l.set("wide", w), l.set("tall", std::min(t, 0.3));
        } else if (kd == "drum") {
            l.set("wide", w), l.set("tall", t);
        } else if (kd == "turned") {
            // the craft's curve, a little changed
            const double foot = rng.range(-0.1, 0.1);
            const double belly = rng.range(-0.1, 0.1);
            const double neck = rng.range(-0.1, 0.1);
            const double lip = rng.range(-0.12, 0.12);
            l.set("wide", w), l.set("tall", t);
            l.set("foot", round2(c.foot + foot)), l.set("belly", round2(c.belly + belly)), l.set("neck", round2(c.neck + neck)), l.set("lip", round2(c.lip + lip));
            l.set("waist", c.waist), l.set("shoulder", c.shoulder);
        } else if (kd == "taper") {
            form({"cone", "pyramid"});
            // narrower above as a rule; wider above (a hopper, a funnel) where the craft's belly sits high
            const double ratio = rng.range(0.0, 0.85);
            const bool hopper = rng.chance(c.belly > 0.6 ? 0.6 : 0.15);
            l.set("tall", t);
            if (hopper) l.set("wide", round2(std::max(0.04, w * std::max(0.3, ratio)))), l.set("top", w);
            else l.set("wide", w), l.set("top", round2(w * ratio));
        } else if (kd == "cap") {
            form({"dome", "cone", "pyramid", "finial", "vault"});
            const double beads = rng.below(4) + 1;
            l.set("wide", w), l.set("tall", std::min(t, 3.0)), l.set("beads", beads);
        } else if (kd == "post") {
            form({"round", "square"});
            const double thin = rng.range(0.12, 0.3);
            l.set("wide", round2(std::clamp(w * thin, 0.04, 0.3))), l.set("tall", t);
        } else if (kd == "legs") {
            form({"splay", "splay", "trestle"});
            const double count = rng.below(3) + 3, top = rng.range(0.15, 0.8), thick = rng.range(0.03, 0.08);
            l.set("count", count), l.set("wide", std::max(0.1, w)), l.set("top", round2(w * top)), l.set("tall", t), l.set("thick", round2(thick));
        } else if (kd == "cage") {
            form({"round", "square"});
            const double bars = rng.below(7) + 3;
            l.set("wide", std::max(0.08, w)), l.set("tall", std::clamp(t, 0.08, 3.0)), l.set("bars", bars);
        } else if (kd == "frame") {
            form({"beam", "arch"});
            const double thick = rng.range(0.05, 0.12);
            l.set("wide", std::max(0.2, w)), l.set("tall", std::max(0.2, t)), l.set("thick", round2(thick));
        } else if (kd == "ring") {
            const double thick = rng.range(0.1, 0.28), deep = rng.range(0.06, 0.2);
            const double across = std::clamp(std::max(w, std::min(t, 1.0)), 0.16, 2.0);
            l.set("wide", round2(across)), l.set("thick", round2(std::max(0.03, across * thick))), l.set("deep", round2(deep));
        } else if (kd == "board") {
            const double tall = rng.range(0.4, 1.0);
            l.set("wide", std::max(0.2, w)), l.set("tall", round2(std::clamp(std::min(t, w * tall * 1.2), 0.12, 2.0)));
        } else if (kd == "banner") {
            form({"straight", "points", "waves"});
            l.set("wide", std::max(0.14, w)), l.set("tall", std::clamp(t, 0.2, 3.0));
        }
        return l;
    }

    // a pole `t` high: a post, or a thin part of another kind
    ThingLine pole(double t) {
        const std::string kd = nth(kinds_[kPole]);
        const double thin = rng.range(0.25, 0.45);
        return body(kd, kd == "post" ? std::max(wide, 0.3) : std::max(0.08, wide * thin), t, main_of);
    }

    bool wants_open(const ThingLine& l) const { return l.kind == "drum" || l.kind == "turned" || (l.kind == "taper" && l.form.empty()); }

    // what a thing stands on: `fw` wide and `fh` high; legs carry a part `top` wide
    void foot(const std::string& name, double fw, double fh, double top) {
        if (name == "none") return;
        const std::string of = rng.chance(0.5) ? main_of : material();
        fw = round2(std::clamp(fw, 0.06, wmax)), fh = round2(std::max(0.03, fh));
        if (name == "plinth") {
            const bool low = fh <= 0.3 && rng.chance(0.5);
            ThingLine l = make("part", low ? "slab" : "block", "", of);
            l.set("wide", fw), l.set("tall", fh);
            push(l, false);
        } else if (name == "steps") {
            const int steps = 2 + rng.below(2);
            for (int i = 0; i < steps; ++i) {
                ThingLine l = make("part", "slab", "", of);
                l.set("wide", round2(std::min(wmax, fw * (1.0 + 0.2 * (steps - 1 - i))))), l.set("tall", round2(std::max(0.03, fh / steps)));
                push(l, false);
            }
        } else if (name == "drum") {
            ThingLine l = make("part", "drum", "", of);
            l.set("wide", fw), l.set("tall", fh);
            push(l, false);
        } else {
            const double count = rng.below(2) + 3, thick = rng.range(0.035, 0.07);
            ThingLine l = make("part", "legs", name == "trestle" ? "trestle" : "splay", of);
            l.set("count", count), l.set("wide", fw), l.set("top", round2(std::clamp(top, 0.06, fw))), l.set("tall", fh), l.set("thick", round2(thick));
            push(l, false);
        }
    }
    bool leggy(const std::string& name) const { return name == "legs" || name == "trestle"; }

    // what closes it above, `ch` high: as wide as what it lies on, or a little wider
    void cap(const std::string& name, double ch) {
        if (name == "none" || parts.empty()) return;
        const ThingLine& below = parts.back().line;
        const std::string of = rng.chance(0.5) ? main_of : material();
        const double under = std::max(0.08, top_width(below)), over = rng.range(0.95, 1.25);
        const double cw = round2(std::clamp(under * over, 0.06, wmax));
        ch = round2(std::max(0.03, ch));
        ThingLine l = name == "lid" ? make("part", "slab", round_part(below) ? "round" : "square", of) : make("part", "cap", name, of);
        const double beads = rng.below(4) + 1;
        l.set("wide", cw), l.set("tall", name == "lid" ? std::min(ch, 0.1) : name == "dome" ? std::min(ch, cw / 2) : ch);
        if (name == "finial") l.set("beads", beads);
        push(l, false);
    }

    // So many of the stack stand together, if the craft groups its things (or `least` at the least): each is narrower.
    void group(double chance, int least = 0, const char* how = nullptr) {
        const int drawn = c.groups_lo + rng.below(c.groups_hi - c.groups_lo + 1);
        const bool grouped = rng.chance(chance);
        const std::string lay = pick(rng, or_else(c.layouts, {{"row", 1}}));
        const int count = std::min(7, std::max(drawn, least));
        if (count < 2 || (least < 2 && (!grouped || c.groups_hi < 2))) return;
        members = count;
        layout = how ? how : lay;
        wmax = layout == "row" ? 0.94 / members : 0.34;
        wide = layout == "row" ? std::min(wide, wmax) : std::min(wide * 0.6, wmax);
    }

    // an arm from a part, and what hangs from it
    void arm_on(std::size_t at, const std::string& kd, const std::string& side, double reach, std::vector<ThingLine> hung) {
        Part& p = parts[at];
        const std::string of = rng.chance(0.6) ? p.line.of : material();
        ThingLine a = make("arm", kd, side, of);
        const double drop = between(rng, 0.04, 0.2), rise = between(rng, 0.12, 0.45), where = between(rng, 0.8, 1.0), thick = between(rng, 0.03, 0.07);
        a.set("long", round2(members > 1 ? std::min(reach, 0.25) : reach)), a.set("drop", drop), a.set("rise", rise), a.set("at", where), a.set("thick", thick);
        p.dress.push_back(a);
        for (ThingLine& h : hung) {
            if (h.word == "part") h.word = "hangs";
            p.dress.push_back(h);
        }
        has_arm = true;
    }
    std::string side_of(bool both) {
        const int which = rng.below(10);
        return both ? "both" : which < 5 ? "east" : "west";
    }
    // how high above the ground a part's top is
    double top_of(std::size_t at) const {
        double z = 0;
        for (std::size_t i = 0; i <= at && i < parts.size(); ++i) z += height_of(parts[i].line) + parts[i].line.number("floats");
        return z;
    }

    ThingLine glow_line(const std::string& kd) {
        ThingLine l = make("glow", kd, "", glow_);
        return l;
    }
    ThingLine pattern_line(const std::string& on) {
        const std::string of = accent(on);
        ThingLine l = make("pattern", "", "", of);
        l.set("rule", c.rule), l.set("cell", cell_), l.set("start", start_);
        l.free = c.free;
        return l;
    }
    ThingLine frieze_line(const std::string& on) {
        const std::string of = accent(on);
        ThingLine l = make("frieze", "", "", of);
        const double at = between(rng, 0.2, 0.85), tall = between(rng, 0.08, 0.24);
        l.set("at", at), l.set("tall", tall), l.set("rule", c.rule), l.set("cell", cell_), l.set("start", start_);
        l.free = c.free;
        return l;
    }
    ThingLine mark_line(const std::string& on) {
        const int which = rng.below(3);
        const std::string way = rng.chance(0.5) ? "east" : "west";
        const std::string of = accent(on);
        ThingLine l = which == 0 ? make("mark", "arrow", way, of) : which == 1 ? make("mark", "bars", "", of) : make("mark", "glyph", "", of);
        const double bars = 2 + rng.below(4), cells = 3 + 2 * rng.below(3);
        if (which == 1) l.set("count", bars);
        if (which == 2) l.set("rule", c.rule), l.set("cells", cells), l.set("start", start_), l.free = c.free;
        return l;
    }

    // ---- the builds of the roles

    // a body that holds something, and its extras: so many bodies of the stack, each on the last
    void bodies_of(Purpose first, Purpose more, int count, double w0, double total, double lo, double hi, double even = 0) {
        const std::vector<double> sh = shares(count, even);
        double last = w0;
        for (int i = 0; i < count; ++i) {
            const double ratio = rng.range(lo, hi);
            const std::string kd = i == 0 ? nth(kinds_[first]) : kind(more);
            const std::string of = i == 0 || one_material ? main_of : material();
            const double w = i == 0 ? w0 : std::clamp(last * ratio, 0.06, wmax);
            const ThingLine l = body(kd, w, std::max(0.05, total * sh[static_cast<std::size_t>(i)]), of);
            push(l);
            last = std::max(0.08, std::max(l.number("wide"), l.kind == "taper" ? l.number("top") : 0.0));
        }
    }
    void open_top(double chance) {
        if (parts.empty()) return;
        ThingLine& l = parts.back().line;
        const double mouth = between(rng, 0.5, 0.9);
        const bool open = rng.chance(std::min(1.0, chance));
        if (open && wants_open(l)) l.set("hollow", mouth);
    }
    // a taper that is wider above: a hopper, a funnel
    void widen_above(ThingLine& l, double w) {
        if (l.kind != "taper" || l.number("top") >= l.number("wide")) return;
        const double narrow = rng.range(0.45, 0.8);
        l.set("wide", round2(std::max(0.06, w * narrow))), l.set("top", round2(w));
    }

    void container() {
        const std::string build = nth(builds_);
        std::string f = nth(feet_);
        const std::string cp = nth(caps_);
        if (build == "hung") {
            // a vessel that hangs: from the beam of a frame, or from an arm of a pole
            const double grow = rng.range(1.6, 2.2);
            const double tall = std::clamp(high * grow, 0.6, 4.7);
            const std::string kd = nth(kinds_[kHolder]);
            const std::string of = one_material ? main_of : material();
            said = "a vessel that hangs";
            stiff = true;
            if (arm == "none") {
                const double across = rng.range(1.1, 1.4), fill = rng.range(0.55, 0.85), part = rng.range(0.3, 0.5);
                const ThingLine fr = body("frame", std::clamp(wide * across, 0.3, wmax), tall, main_of);
                const double room = std::max(0.1, fr.number("wide") - 2 * fr.number("thick"));
                ThingLine v = body(kd, std::clamp(room * fill, 0.1, 0.9), tall * part, of);
                open_or_lid(v);
                v.word = "hangs";
                const std::size_t at = push(fr);
                parts[at].dress.push_back(v);
                has_arm = true;
            } else {
                const double base = rng.range(0.5, 0.8), low = rng.range(0.04, 0.08), fill = rng.range(0.6, 0.9), part = rng.range(0.5, 0.8), reach = rng.range(0.2, 0.4);
                if (f == "plinth" || f == "steps" || f == "drum") foot(f, wide * base, tall * low, 0);
                const ThingLine p = pole(tall * (cp == "none" ? 1.0 : 0.92));
                const std::size_t at = push(p);
                cap(cp, tall * 0.08);
                ThingLine v = body(kd, std::clamp(wide * fill, 0.14, 0.8), std::min(high * part, tall * 0.5), of);
                open_or_lid(v);
                const std::string side = side_of(false);
                arm_on(at, arm, side, std::max(reach, v.number("wide") / 2 + 0.06), {v});
            }
            return;
        }
        if (build == "tub") {
            // a wide, low vessel, open above
            group(0.25);
            const double across = rng.range(1.15, 1.4), part = rng.range(0.5, 0.75), low = rng.range(0.08, 0.2), under = rng.range(0.7, 1.0);
            const double w = std::clamp(wide * across, 0.16, wmax), t = std::max(0.12, high * part);
            const bool use_foot = f != "none" && n >= 2;
            if (use_foot) foot(f, w * under, high * low, w * 0.6);
            ThingLine b = body(nth(kinds_[kBowl]), w, t, main_of);
            widen_above(b, w);
            const double mouth = between(rng, 0.75, 0.92);
            if (wants_open(b)) b.set("hollow", mouth);
            push(b);
            said = "a tub";
            return;
        }
        if (build == "pile") {
            // vessels piled on one another
            group(0.3);
            const int count = std::clamp(n, 2, 6);
            bodies_of(kHolder, kHolder, count, wide, high * (0.9 + 0.25 * std::min(count, 4)), 0.72, 1.08, 2.0);
            open_top(c.hollow);
            said = "a pile of " + std::to_string(count);
            return;
        }
        // a jar, or a vessel on a stand: a foot, a body (and more of them, if the craft stacks high), a lid or a cap
        const bool stand = build == "stand";
        group(stand ? 0.2 : 0.4);
        if (stand && !leggy(f)) f = rng.chance(0.6) ? "legs" : "trestle";
        const bool use_foot = f != "none" && (n >= 2 || stand);
        const bool use_cap = cp != "none" && n - (use_foot ? 1 : 0) >= 2;
        const int count = std::clamp(n - (use_foot ? 1 : 0) - (use_cap ? 1 : 0), 1, 4);
        const double fpart = !use_foot ? 0 : stand ? rng.range(0.3, 0.5) : leggy(f) ? rng.range(0.2, 0.4) : rng.range(0.06, 0.16);
        const double cpart = !use_cap ? 0 : rng.range(0.1, 0.25);
        const double under = leggy(f) ? rng.range(0.85, 1.1) : rng.range(0.75, 1.2), top = rng.range(0.5, 0.9);
        const double total = stand ? high * 1.3 : high;
        if (use_foot) foot(f, wide * under, total * fpart, wide * top);
        bodies_of(kHolder, kHolder, count, wide, total * (1 - fpart - cpart), 0.5, 1.05);
        if (use_cap) cap(cp, total * cpart);
        else open_top(c.hollow + 0.3);
        said = stand ? "a vessel on a stand" : "a jar";
    }
    // a vessel that hangs is open above, or closed by a lid of its own (a cap is a part of its own under an arm)
    void open_or_lid(ThingLine& v) {
        const double mouth = between(rng, 0.6, 0.9);
        if (wants_open(v) && rng.chance(0.7)) v.set("hollow", mouth);
    }

    void light() {
        const std::string build = nth(builds_);
        const std::string f = nth(feet_), cp = nth(caps_);
        int lamps = c.lamps_lo + rng.below(c.lamps_hi - c.lamps_lo + 1);
        const bool thin = c.slender > 0.45;
        if (build == "fire") {
            // a fire in a bowl: on legs, on a pedestal, on a stack; so many bowls, if it has so many lights
            if (lamps > 1) group(1.0, lamps);
            const int stem = std::clamp(n - 2, 0, 3);
            const bool use_foot = f != "none";
            const double bowl_part = rng.range(0.12, 0.28), leg_part = rng.range(0.3, 0.5), low = rng.range(0.05, 0.15), under = rng.range(0.8, 1.1), top = rng.range(0.4, 0.8);
            double bowl = std::clamp(high * bowl_part, 0.1, 0.8);
            const double rest = high - bowl;
            const double fh = !use_foot ? 0 : leggy(f) ? rest * (stem > 0 ? leg_part : 1.0) : std::min(rest, high * low);
            if (stem == 0 && !(use_foot && leggy(f))) bowl = high - fh;
            if (use_foot) foot(f, wide * under, fh, wide * top);
            if (stem > 0) {
                const double slim = rng.range(0.35, 0.6);
                bodies_of(thin ? kPole : kPillar, kPillar, stem, wide * slim, rest - fh, 0.7, 1.2, 1.0);
            }
            ThingLine b = body(nth(kinds_[kBowl]), wide, bowl, one_material ? main_of : material());
            widen_above(b, wide);
            const double mouth = between(rng, 0.6, 0.9);
            if (wants_open(b)) b.set("hollow", mouth);
            const std::size_t at = push(b);
            parts[at].dress.push_back(glow_line("fire"));
            said = members > 1 ? "fires in bowls" : "a fire in a bowl";
            return;
        }
        if (build == "cage") {
            const double across = rng.range(0.5, 0.8), slim = rng.range(1.0, 1.6);
            if (arm != "none") {
                // lanterns that hang from the arms of a pole (from both, if it has two lights or more)
                const double base = rng.range(0.5, 0.9), low = rng.range(0.03, 0.07), reach = rng.range(0.25, 0.5);
                if (f == "plinth" || f == "steps" || f == "drum") foot(f, std::max(0.16, wide * base), high * low, 0);
                const ThingLine p = pole(high * (cp == "none" ? 1.0 : 0.92));
                const std::size_t at = push(p);
                cap(cp, high * 0.08);
                const double cw = std::clamp(wide * across, 0.18, 0.5), ct = std::clamp(cw * slim, 0.2, 0.8);
                std::vector<ThingLine> hung;
                if (rng.chance(0.5)) {
                    ThingLine hood = make("hangs", "cap", "cone", material());
                    hood.set("wide", round2(cw * 1.25)), hood.set("tall", round2(std::max(0.05, cw * 0.4)));
                    hung.push_back(hood);
                }
                const bool both = lamps >= 2 && rng.chance(0.75);
                const int each = std::clamp((lamps + (both ? 1 : 0)) / (both ? 2 : 1), 1, 3);
                for (int i = 0; i < each; ++i) {
                    ThingLine cage = body("cage", cw, ct, material());
                    cage.word = "hangs";
                    hung.push_back(cage);
                    hung.push_back(glow_line("pane"));
                }
                const std::string side = side_of(both);
                arm_on(at, arm, side, std::max(reach, cw / 2 + 0.08), hung);
                said = both || each > 1 ? "lanterns that hang" : "a lantern that hangs";
                stiff = true;
                return;
            }
            if (rng.chance(0.5)) {
                // lanterns that hang in a frame, one under another from its beam
                const double fw = rng.range(1.1, 1.5), fill = rng.range(0.5, 0.8);
                const int count = std::clamp(lamps, 1, 3);
                const ThingLine fr = body("frame", std::clamp(std::max(wide, 0.4) * fw, 0.4, wmax), high, main_of);
                const double room = std::max(0.12, fr.number("wide") - 2 * fr.number("thick") - 0.06);
                const double cw = std::clamp(room * fill, 0.12, 0.5), ct = std::clamp(cw * slim, 0.14, std::max(0.14, high * 0.6 / count));
                const std::size_t at = push(fr);
                for (int i = 0; i < count; ++i) {
                    ThingLine cage = body("cage", cw, ct, material());
                    cage.word = "hangs";
                    parts[at].dress.push_back(cage);
                    parts[at].dress.push_back(glow_line("pane"));
                }
                has_arm = true, stiff = true;
                said = count > 1 ? "lanterns that hang in a frame" : "a lantern that hangs in a frame";
                return;
            }
            // a lantern stands on a pole or a pillar, under a cap; so many lanterns on one another, if it has so many lights
            const int stem = std::clamp(n - 2, 1, 3), count = std::clamp(lamps, 1, 4);
            const double stem_part = rng.range(0.5, 0.72), low = rng.range(0.04, 0.1), under = rng.range(0.6, 1.0), thinner = rng.range(0.35, 0.6), cap_part = rng.range(0.06, 0.14);
            const bool use_foot = f != "none";
            const double fh = use_foot ? (leggy(f) ? high * stem_part * 0.5 : high * low) : 0;
            if (use_foot) foot(f, wide * under, fh, wide * 0.5);
            bodies_of(thin ? kPole : kPillar, kPillar, stem, wide * thinner, std::max(0.1, high * stem_part - fh), 0.7, 1.2, 1.0);
            const double room = high * (1 - stem_part - cap_part), cw = std::clamp(wide * rng.range(0.85, 1.2), 0.2, wmax);
            for (int i = 0; i < count; ++i) {
                ThingLine cage = body("cage", cw * (1 - 0.12 * i), std::max(0.14, room / count), material());
                const std::size_t at = push(cage);
                parts[at].dress.push_back(glow_line("pane"));
            }
            cap(cp == "none" ? "cone" : cp, high * cap_part);
            said = count > 1 ? "lanterns on a post" : "a lantern on a post";
            return;
        }
        if (build == "glass") {
            // a form of glass that glows whole: on a foot, on a pole; so many of them, if it has so many lights
            if (lamps > 3) group(1.0, lamps);
            const int count = members > 1 ? 1 : std::clamp(lamps, 1, 3), stem = n >= 3 ? std::clamp(n - 2, 1, 2) : 0;
            const double stem_part = stem > 0 ? rng.range(0.3, 0.65) : 0.0, low = rng.range(0.05, 0.14), under = rng.range(0.7, 1.1), thinner = rng.range(0.3, 0.55);
            const bool use_foot = f != "none" && n >= 2;
            const double fh = use_foot ? (leggy(f) ? high * 0.25 : high * low) : 0;
            if (use_foot) foot(f, wide * under, fh, wide * 0.6);
            if (stem > 0) bodies_of(thin ? kPole : kPillar, kPillar, stem, wide * thinner, std::max(0.1, high * stem_part), 0.7, 1.2, 1.0);
            const double room = std::max(0.15, high - fh - high * stem_part);
            double w = wide;
            for (int i = 0; i < count; ++i) {
                if (i > 0) {
                    ThingLine collar = make("part", "slab", "round", main_of);
                    collar.set("wide", round2(w * 0.8)), collar.set("tall", 0.04);
                    push(collar, false);
                }
                const std::string kd = i == 0 ? nth(kinds_[kHead]) : kind(kHead);
                ThingLine g = body(kd == "frame" || kd == "board" || kd == "banner" ? "turned" : kd, w, room / count, "glass");
                const std::size_t at = push(g, false);
                parts[at].dress.push_back(glow_line("whole"));
                w = std::max(0.12, w * rng.range(0.6, 1.0));
            }
            if (cp != "none" && rng.chance(0.5)) cap(cp, high * 0.1);
            said = count > 1 || members > 1 ? "forms of glass that glow" : "a form of glass that glows";
            return;
        }
        // a pillar with slots, bands or panes of light: so many as it has lights
        const bool use_foot = f != "none" && !leggy(f) && n >= 2, use_cap = cp != "none" && n >= 2;
        const int count = std::clamp(n - (use_foot ? 1 : 0) - (use_cap ? 1 : 0), 1, 4);
        const double low = rng.range(0.05, 0.14), cap_part = use_cap ? rng.range(0.08, 0.2) : 0.0, across = build == "pane" ? rng.range(0.7, 1.0) : rng.range(0.55, 0.95), under = rng.range(1.0, 1.3);
        const double fh = use_foot ? high * low : 0, w0 = std::max(0.16, wide * across);
        if (use_foot) foot(f, w0 * under, fh, w0);
        const std::size_t first = parts.size();
        bodies_of(kPillar, kPillar, count, w0, high - fh - high * cap_part, 0.7, 1.2, 1.5);
        const std::size_t last = parts.size() - 1;
        if (use_cap) cap(cp, high * cap_part);
        lamps = std::clamp(lamps, 1, 7);
        for (int i = 0; i < lamps; ++i) {
            // from the top body down, turn about; several on one body stand over one another
            const std::size_t at = last - static_cast<std::size_t>(i) % (last - first + 1);
            const int on = (lamps - 1 - (i % static_cast<int>(last - first + 1))) / static_cast<int>(last - first + 1) + 1, nth_on = i / static_cast<int>(last - first + 1);
            const ThingLine& b = parts[at].line;
            ThingLine g = glow_line(build);
            const double tall = height_of(b);
            g.set("at", round2((nth_on + 0.5) / on));
            if (build == "slot") g.set("tall", round2(std::max(0.06, tall / on * 0.6)));
            if (build == "band") g.set("tall", round2(std::clamp(tall * 0.08, 0.04, 0.12)));
            if (build == "pane") g.set("tall", round2(std::max(0.06, tall / on * 0.6))), g.set("wide", round2(std::max(0.06, b.number("wide") * 0.5)));
            parts[at].dress.push_back(g);
        }
        said = "a pillar with " + std::string(lamps == 1 ? article(build) : std::to_string(lamps) + " " + build + "s") + " of light";
    }

    void marker() {
        const std::string build = nth(builds_);
        const std::string f = nth(feet_), cp = nth(caps_);
        if (build == "board" || build == "banner") {
            const bool flag = build == "banner";
            const double bw = rng.range(0.8, 1.2), bt = rng.range(0.45, 0.9), fw = rng.range(0.6, 1.0), ft = rng.range(0.35, 0.6);
            const double w = flag ? std::clamp(wide * fw, 0.2, 0.7) : std::clamp(std::max(wide, 0.35) * bw, 0.25, 0.95), t = flag ? std::clamp(high * ft, 0.3, 2.2) : w * bt;
            const std::string of = flag ? "cloth" : material();
            ThingLine sign = body(flag ? "banner" : "board", w, t, of);
            if (!flag) sign.set("tall", round2(std::clamp(t, 0.12, 2.0)));
            const ThingLine shows = flag ? pattern_line(of) : mark_line(of);
            const double base = rng.range(0.5, 0.9), low = rng.range(0.03, 0.07), reach = rng.range(0.2, 0.4);
            const bool framed = rng.chance(flag ? 0.6 : 0.35);
            stiff = true;
            if (arm != "none") {
                if (f == "plinth" || f == "steps" || f == "drum") foot(f, std::max(0.16, wide * base), high * low, 0);
                const double tall = flag ? std::min(4.7, std::max(high, t * 1.5)) : high;
                const ThingLine p = pole(tall * (cp == "none" ? 1.0 : 0.92));
                const std::size_t at = push(p);
                cap(cp, tall * 0.08);
                sign.set("tall", round2(std::min(sign.number("tall"), std::max(0.12, tall * 0.6))));
                const std::string side = side_of(false);
                arm_on(at, arm, side, std::max(reach, sign.number("wide") + 0.04), {sign, shows});
                // (it hangs from under the arm, along it: half way out)
                for (ThingLine& l : parts[at].dress)
                    if (l.word == "arm" && l.kind != "crook") l.set("along", 0.5);
                said = flag ? "a banner on a pole" : "a board that hangs";
            } else if (framed) {
                const double thick = 0.08;
                ThingLine fr = body("frame", std::clamp(sign.number("wide") + 2 * thick + 0.1, 0.3, wmax), std::max(high, sign.number("tall") * 1.4), main_of);
                fr.set("thick", thick);
                sign.set("wide", round2(std::max(0.14, fr.number("wide") - 2 * thick - 0.08)));
                sign.set("tall", round2(std::min(sign.number("tall"), fr.number("tall") * 0.6)));
                sign.word = "hangs";
                const std::size_t at = push(fr);
                parts[at].dress.push_back(sign);
                parts[at].dress.push_back(shows);
                has_arm = true;
                said = flag ? "a banner in a frame" : "a board in a frame";
            } else {
                if (f == "plinth" || f == "steps" || f == "drum") foot(f, std::max(0.16, wide * base), high * low, 0);
                const ThingLine p = pole(std::max(0.2, high - sign.number("tall")));
                push(p);
                const std::size_t at = push(sign, false);
                parts[at].dress.push_back(shows);
                said = flag ? "a standard" : "a board on a post";
            }
            return;
        }
        if (build == "frieze") {
            // a totem: bodies on one another, friezes and bands round them
            group(0.2);
            const int count = std::clamp(std::max(n, 3), 3, 9);
            const double across = rng.range(0.55, 0.85), cap_part = cp == "none" ? 0.0 : rng.range(0.06, 0.14);
            const std::size_t first = parts.size();
            bodies_of(kPillar, kAny, count, std::max(0.14, wide * across), high * (1 - cap_part) * (1.0 + 0.06 * count), 0.75, 1.3, 2.0);
            for (std::size_t i = first; i < parts.size(); ++i) {
                if ((i - first) % 2 == 0) parts[i].dress.push_back(frieze_line(parts[i].line.of));
            }
            cap(cp, high * cap_part);
            said = "a totem of " + std::to_string(count) + " parts";
            return;
        }
        if (build == "bare") {
            const int which = (k_ + rng.below(2)) % 3;
            if (which == 0) {
                // a cairn: stones that stand together, each smaller than the last
                group(1.0, 2 + rng.below(6));
                const double part = rng.range(0.3, 0.5);
                bodies_of(kStone, kStone, 1, wide, std::max(0.12, high * part), 1, 1);
                if (cp != "none" && rng.chance(0.3)) cap(cp, high * 0.08);
                said = layout == "cluster" ? "a cairn" : std::to_string(members) + " stones in a " + layout;
            } else if (which == 1) {
                // stones piled, each a little aside
                const int count = 3 + rng.below(3);
                bodies_of(kStone, kStone, count, wide, high * 0.7, 0.6, 0.92, 2.0);
                for (std::size_t i = 1; i < parts.size(); ++i) {
                    const double room = std::max(0.0, (top_width(parts[i - 1].line) + foot_span(parts[i].line)) / 2 - 0.14), step = rng.range(-0.6, 0.6);
                    if (!stands_on_feet(parts[i].line)) parts[i].line.set("aside", round2(room * step));
                }
                said = "a pile of " + std::to_string(count) + " stones";
            } else {
                // a standing stone, that leans a little
                const double across = rng.range(0.5, 0.85), lean = rng.range(-0.1, 0.1);
                bodies_of(kStone, kStone, 1, wide * across, high, 1, 1);
                r.lean = round2(lean);
                said = "a standing stone";
            }
            stiff = true;
            return;
        }
        // a stele: a pillar that shows a mark on its front
        group(0.2);
        const bool use_foot = f != "none" && !leggy(f), use_cap = cp != "none";
        const double low = rng.range(0.05, 0.14), cap_part = use_cap ? rng.range(0.08, 0.18) : 0.0, across = rng.range(0.65, 1.0), under = rng.range(1.0, 1.3);
        const double fh = use_foot ? high * low : 0, w0 = std::max(0.2, wide * across);
        if (use_foot) foot(f, w0 * under, fh, w0);
        const std::size_t first = parts.size();
        bodies_of(kPillar, kPillar, std::clamp(n - (use_foot ? 1 : 0) - (use_cap ? 1 : 0), 1, 3), w0, high - fh - high * cap_part, 0.7, 1.1);
        // (a taper that carries a mark keeps a front to show it on)
        ThingLine& stele = parts[first].line;
        if (stele.kind == "taper" && stele.number("top") < 0.5 * stele.number("wide")) stele.set("top", round2(0.6 * stele.number("wide")));
        parts[first].dress.push_back(mark_line(stele.of));
        if (use_cap) cap(cp, high * cap_part);
        said = "a stele";
    }

    void monument() {
        const std::string build = nth(builds_);
        const std::string f = nth(feet_), cp = nth(caps_);
        const double low = rng.range(0.05, 0.12);
        if (build == "spire") {
            // steps, and a tall thin body on them, under a cap
            const int steps = 1 + rng.below(3);
            const double slim = rng.range(0.35, 0.6), cap_part = rng.range(0.06, 0.14), base = rng.range(1.0, 1.25);
            const double fh = high * low * steps * 0.6;
            for (int i = 0; i < steps; ++i) {
                ThingLine l = make("part", "slab", "", main_of);
                l.set("wide", round2(std::min(wmax, wide * base * (1.0 - 0.18 * i)))), l.set("tall", round2(std::max(0.04, fh / steps)));
                push(l, false);
            }
            bodies_of(kPillar, kPillar, std::clamp(n - steps - 1, 1, 3), std::max(0.1, wide * slim), high - fh - high * cap_part, 0.5, 0.95);
            cap(cp == "none" ? "pyramid" : cp, high * cap_part);
            said = "a spire on steps";
            return;
        }
        if (build == "ring") {
            // a ring that stands (or an arch), on a foot
            const double across = rng.range(0.9, 1.3), under = rng.range(0.6, 1.0);
            const bool arch = rng.chance(0.3);
            const bool use_foot = f != "none" && !leggy(f);
            const double fh = use_foot ? high * low * 1.5 : 0;
            if (use_foot) foot(f, wide * under, fh, wide);
            if (n >= 3) {
                const double part = rng.range(0.15, 0.35), slim = rng.range(0.4, 0.8);
                bodies_of(kPillar, kPillar, std::min(n - 2, 2), wide * slim, high * part, 0.7, 1.1, 1.0);
            }
            if (arch) {
                ThingLine a = body("frame", std::clamp(std::max(wide, 0.5) * across, 0.3, wmax), std::max(0.4, high - top_now()), main_of);
                a.form = "arch";
                push(a);
            } else {
                ThingLine ring = body("ring", std::clamp(std::max(wide, 0.5) * across, 0.3, std::min(wmax, std::max(0.3, high - top_now()))), 1.0, main_of);
                push(ring);
            }
            said = arch ? "an arch" : "a standing ring";
            return;
        }
        if (build == "hover") {
            // a pedestal, and a form that floats over it (and one more over that, at times)
            const double part = rng.range(0.25, 0.45), slim = rng.range(0.5, 0.9), across = rng.range(0.7, 1.2), gap = between(rng, 0.08, 0.35), head = rng.range(0.25, 0.45);
            bodies_of(kPillar, kPillar, 1, wide * slim, high * part, 1, 1);
            const std::string kd = nth(kinds_[kHead]);
            ThingLine h = body(kd, std::clamp(wide * across, 0.12, wmax), high * head, one_material ? main_of : material());
            h.set("floats", gap);
            push(h);
            if (rng.chance(0.4)) {
                const double gap2 = between(rng, 0.06, 0.25), less = rng.range(0.4, 0.8);
                const std::string kd2 = kind(kHead);
                ThingLine h2 = body(kd2, std::clamp(wide * across * less, 0.1, wmax), high * head * less, one_material ? main_of : material());
                h2.set("floats", gap2);
                push(h2);
            }
            said = "a form that floats over its pedestal";
            stiff = true;
            return;
        }
        if (build == "henge") {
            // stones that stand together: in a ring, a row or a cluster
            group(1.0, 2 + rng.below(6));
            const double part = rng.range(0.5, 0.9);
            bodies_of(kStone, kStone, std::clamp(n - 1, 1, 2), wide, high * part, 0.6, 1.1);
            if (cp != "none" && rng.chance(0.5)) cap(cp, high * 0.1);
            said = std::to_string(members) + " stones in a " + layout;
            return;
        }
        if (build == "head") {
            // a great head on a thin post
            const double part = rng.range(0.5, 0.72), across = rng.range(1.1, 1.7);
            const ThingLine p = pole(high * part);
            push(p);
            const std::string kd = nth(kinds_[kHead]);
            ThingLine h = body(kd, std::clamp(wide * across, 0.3, wmax), high * (1 - part), one_material ? main_of : material());
            push(h);
            if (cp != "none" && rng.chance(0.4)) cap(cp, high * 0.08);
            said = "a great head on a thin post";
            return;
        }
        if (build == "gate") {
            // a frame, and what hangs in it
            const double across = rng.range(1.1, 1.4), part = rng.range(0.25, 0.5), fill = rng.range(0.4, 0.8);
            ThingLine fr = body("frame", std::clamp(wide * across, 0.4, wmax), high, main_of);
            const double room = std::max(0.1, fr.number("wide") - 2 * fr.number("thick") - 0.06);
            const int count = 1 + rng.below(2);
            std::vector<ThingLine> hung;
            for (int i = 0; i < count; ++i) {
                const std::string kd = kind(kAny);
                const std::string of = material();
                ThingLine h = body(kd == "frame" || kd == "legs" ? "ring" : kd, std::min(room, std::max(0.12, room * fill)), high * part / count, of);
                h.word = "hangs";
                hung.push_back(h);
                if (h.kind == "banner") hung.push_back(pattern_line(of));
                if (h.kind == "board") hung.push_back(mark_line(of));
            }
            const std::size_t at = push(fr);
            for (const ThingLine& h : hung) parts[at].dress.push_back(h);
            has_arm = true;
            stiff = true;
            said = "a gate, and what hangs in it";
            return;
        }
        // forms on one another: any of the craft's kinds, each much wider or narrower than the last
        const bool use_foot = f != "none" && n >= 3, use_cap = cp != "none" && n >= 3;
        const int count = std::clamp(n - (use_foot ? 1 : 0) - (use_cap ? 1 : 0), 2, 9);
        const double cap_part = use_cap ? rng.range(0.06, 0.16) : 0.0, under = rng.range(0.8, 1.2);
        const double fh = use_foot ? (leggy(f) ? high * 0.2 : high * low) : 0;
        if (use_foot) foot(f, wide * under, fh, wide * 0.6);
        bodies_of(kAny, kAny, count, wide * 0.8, high - fh - high * cap_part, 0.4, 1.6, 0.5);
        if (use_cap) cap(cp, high * cap_part);
        said = "a stack of " + std::to_string(count) + " forms";
    }
    double top_now() const { return parts.empty() ? 0.0 : top_of(parts.size() - 1); }

    // ---- the dress of the craft: bands, studs, a frieze, a pattern, panels, lugs
    void dress() {
        std::vector<std::size_t> bodies;
        for (std::size_t i = 0; i < parts.size(); ++i)
            if (parts[i].body) bodies.push_back(i);
        if (bodies.empty()) return;
        const auto body_at = [&](int which) -> Part& { return parts[bodies[static_cast<std::size_t>(which) % bodies.size()]]; };
        const int count = static_cast<int>(bodies.size());
        const int bands = c.bands_lo + rng.below(c.bands_hi - c.bands_lo + 1);
        for (int i = 0; i < bands; ++i) {
            Part& p = body_at(rng.below(count));
            const std::string of = accent(p.line.of);
            ThingLine l = make("band", "", "", of);
            const double at = between(rng, 0.05, 0.95), tall = between(rng, 0.03, 0.09);
            l.set("at", at), l.set("tall", tall);
            p.dress.push_back(l);
        }
        for (int i = 0; i < count; ++i) {
            Part& p = body_at(i);
            if (rng.chance(c.studs)) {
                const std::string of = accent(p.line.of);
                ThingLine l = make("studs", "", "", of);
                const double at = between(rng, 0.1, 0.9), every = between(rng, 0.07, 0.2);
                l.set("at", at), l.set("every", every);
                p.dress.push_back(l);
            }
            if (rng.chance(c.pattern)) p.dress.push_back(pattern_line(p.line.of));
            // a mark on a front, at times: where the craft patterns its parts, more often
            const bool shows = rng.chance(0.05 + 0.3 * c.pattern);
            bool marked = false;
            for (const ThingLine& l : p.dress) marked = marked || l.word == "mark";
            const bool front = p.line.kind == "block" || p.line.kind == "slab" || p.line.kind == "board" || (p.line.kind == "taper" && p.line.form == "pyramid");
            if (shows && front && !marked) p.dress.push_back(mark_line(p.line.of));
            const std::string panel = pick(rng, or_else(c.panels, {{"none", 1}}));
            const bool anyway = rng.chance(0.25);
            if (panel != "none" && (p.line.kind == "block" || anyway)) {
                ThingLine l = make("panel", panel);
                const double pc = between(rng, 0.12, 0.4);
                if (rng.chance(0.5)) l.set("rule", c.rule), l.set("start", start_), l.free = c.free;
                l.set("cell", pc);
                p.dress.push_back(l);
            }
        }
        bool frieze = false;
        for (const std::string& on : c.frieze_on) frieze = frieze || on == r.role;
        for (const ThingLine& l : body_at(0).dress) frieze = frieze && l.word != "frieze";
        if (frieze) body_at(0).dress.push_back(frieze_line(body_at(0).line.of));
        const std::string lugs = pick(rng, or_else(c.lugs, {{"none", 1}}));
        const bool held = role_ == 0 || rng.chance(0.3);
        if (lugs != "none" && held) {
            Part& p = body_at(0);
            const int side = rng.below(10);
            const std::string of = accent("");
            ThingLine l = make("lugs", lugs, side < 7 ? "both" : side == 7 ? "east" : "west", of);
            const double at = between(rng, 0.45, 0.92), size = between(rng, 0.08, 0.2);
            l.set("at", at), l.set("size", size);
            p.dress.push_back(l);
        }
    }

    // ---- a thing that is no light glows as well, if the craft lights its things: a slot, a band or a pane of its light
    // on a body, the whole of a body, or a fire on its top
    void glow_others() {
        if (role_ == 1 || c.lit <= 0 || parts.empty()) return;
        const bool lit = rng.chance(c.lit);
        const int which = rng.below(5), at_random = rng.below(64);
        const double where = between(rng, 0.3, 0.8);
        std::vector<std::size_t> bodies;
        for (std::size_t i = 0; i < parts.size(); ++i)
            if (parts[i].body && !stands_on_feet(parts[i].line) && parts[i].line.kind != "ring") bodies.push_back(i);
        if (!lit || bodies.empty()) return;
        static const char* const kKinds[5] = {"slot", "band", "pane", "whole", "fire"};
        Part& p = parts[which == 4 ? parts.size() - 1 : bodies[static_cast<std::size_t>(at_random) % bodies.size()]];
        ThingLine g = glow_line(kKinds[which]);
        const double tall = height_of(p.line);
        if (which < 3) g.set("at", where);
        if (which == 0) g.set("tall", round2(std::max(0.06, tall * 0.5)));
        if (which == 1) g.set("tall", round2(std::clamp(tall * 0.1, 0.04, 0.12)));
        if (which == 2) g.set("tall", round2(std::max(0.06, tall * 0.4))), g.set("wide", round2(std::max(0.06, p.line.number("wide") * 0.5)));
        if (which == 4 && wants_open(p.line) && p.line.number("hollow") <= 0) p.line.set("hollow", 0.8);
        p.dress.push_back(g);
    }

    // ---- an arm on a thing that has none, and a part or two of the craft's that hang from it
    void extras() {
        if (has_arm || arm == "none") return;
        const bool wants = rng.chance(role_ == 0 || role_ == 3 ? 0.3 : 0.5);
        std::size_t at = parts.size();
        double best = 0.55;
        for (std::size_t i = 0; i < parts.size(); ++i)
            if (parts[i].body && height_of(parts[i].line) >= 0.4 && top_of(i) > best) best = top_of(i), at = i;
        if (!wants || at == parts.size()) return;
        const double room = top_of(at);
        const int count = 1 + rng.below(2);
        std::vector<ThingLine> hung;
        double widest = 0.1;
        for (int i = 0; i < count; ++i) {
            const double w = between(rng, 0.16, 0.36), t = between(rng, 0.16, 0.45);
            const std::string kd = kind(kAny);
            const std::string of = material();
            ThingLine l = body(kd == "frame" || kd == "legs" ? "ring" : kd, members > 1 ? std::min(w, 0.2) : w, std::clamp(std::min(t, room * 0.6 / count), 0.06, 3.0), of);
            l.word = "hangs";
            widest = std::max(widest, l.number("wide"));
            hung.push_back(l);
            if (l.kind == "banner") hung.push_back(pattern_line(of));
            if (l.kind == "board") hung.push_back(mark_line(of));
        }
        const double reach = between(rng, 0.18, 0.45);
        const std::string side = side_of(rng.chance(0.25));
        arm_on(at, arm, side, std::max(reach, widest / 2 + 0.06), hung);
    }

    // ---- off the axis: a lean, steps aside, parts that float
    void off_axis() {
        if (stiff) return;
        for (std::size_t i = 1; i < parts.size(); ++i) {
            ThingLine& l = parts[i].line;
            const ThingLine& under = parts[i - 1].line;
            const double part = rng.range(0.3, 0.95), way = rng.chance(0.5) ? 1.0 : -1.0;
            const bool steps = c.aside > 0 && rng.chance(c.aside);
            const double gap = between(rng, 0.06, 0.4);
            const bool floats = c.floats > 0 && rng.chance(c.floats);
            // as far as it still stands on what is below it, with a hand's breadth to spare
            const double room = (top_width(under) + foot_span(l)) / 2 - 0.14;
            if (steps && room > 0.02 && !stands_on_feet(l) && carries_feet(under, 0.05)) l.set("aside", round2(way * room * part));
            if (floats) l.set("floats", gap);
        }
        if (c.lean > 0) {
            // as far as each part still stands on the one below it
            double most = 0.6;
            for (std::size_t i = 1; i < parts.size(); ++i) {
                const ThingLine& under = parts[i - 1].line;
                if (parts[i].line.number("floats") > 0) continue;
                const double room = (top_width(under) + foot_span(parts[i].line)) / 2 - 0.14 - std::fabs(parts[i].line.number("aside"));
                most = std::min(most, std::max(0.0, room) / std::max(0.05, height_of(under)));
            }
            const double lean = rng.range(0.3, 1.0), way = rng.chance(0.5) ? 1.0 : -1.0;
            const bool leans = rng.chance(0.6);
            if (leans && most >= 0.02) r.lean = round2(way * std::min(c.lean * lean, most));
        }
    }

    // ---- what stands on feet finds them room: a slab under it, if what is below does not carry them
    void stand_feet() {
        for (std::size_t i = 1; i < parts.size(); ++i) {
            const ThingLine l = parts[i].line;
            if (!stands_on_feet(l) || l.number("floats") > 0) continue;
            if (carries_feet(parts[i - 1].line, l.number("wide"))) continue;
            ThingLine slab = make("part", "slab", "square", parts[i - 1].line.of);
            slab.set("wide", std::min(2.0, round2(l.number("wide") + 0.02))), slab.set("tall", 0.05);
            parts.insert(parts.begin() + static_cast<std::ptrdiff_t>(i), Part{slab, {}, false});
            ++i;
        }
    }

    // ---- written out: the group, then each part with its dress; and its note, in words
    void write() {
        // (no taller than a map can place)
        double tall = 0;
        for (const Part& p : parts) tall += height_of(p.line) + p.line.number("floats");
        if (tall > 4.8)
            for (Part& p : parts) {
                p.line.set("tall", round2(std::max(0.04, p.line.number("tall") * 4.8 / tall)));
                if (p.line.kind == "ring") p.line.set("wide", round2(std::max(0.16, p.line.number("wide") * 4.8 / tall)));
            }
        if (members > 1) {
            ThingLine g = make("group", layout);
            double widest = 0.05;
            for (const Part& p : parts) widest = std::max(widest, std::max(p.line.number("wide"), p.line.kind == "taper" ? p.line.number("top") : 0.0));
            const double apart = rng.range(1.0, 1.2), ring = rng.range(0.2, 0.42), fall = between(rng, 0.0, 0.45);
            const double spread = layout == "row" ? std::min(widest * apart, (0.96 - widest) / (members - 1)) : std::min(ring, 0.48 - widest / 2);
            g.set("count", members), g.set("spread", round2(std::max(0.03, spread))), g.set("fall", fall);
            r.lines.push_back(g);
        }
        std::string words;
        int told = 0;
        const int all = static_cast<int>(parts.size());
        for (const Part& p : parts) {
            r.lines.push_back(p.line);
            for (const ThingLine& d : p.dress) r.lines.push_back(d);
            if (told < 5) words += (told == 0 ? "" : told + 1 == std::min(all, 5) ? " and " : ", ") + article(part_word(p.line));
            ++told;
        }
        for (ThingLine& l : r.lines)
            for (auto& kv : l.numbers) kv.second = round2(kv.second);
        std::string note = said.empty() ? "" : said + ": ";
        if (members > 1 && said.find(" in a ") == std::string::npos) note += std::to_string(members) + " in a " + layout + ", each ";
        note += words + (all > 5 ? " and more" : "") + (all > 1 ? ", from the foot up" : "") + "; of " + main_of;
        int lights = 0, hung = 0;
        std::string extra;
        for (const ThingLine& l : r.lines) {
            if (l.word == "glow") ++lights;
            if (l.word == "hangs") ++hung, extra += std::string(hung == 1 ? "; from it hangs " : " and ") + article(part_word(l));
            if (l.word == "arm") extra += "; " + article(l.kind == "straight" ? "straight arm" : l.kind) + (l.form == "both" ? " to both sides" : "");
            if (l.word == "mark") extra += "; " + article(l.kind) + " for a mark";
            if (l.word == "frieze") extra += "; a frieze of rule " + std::to_string(static_cast<int>(l.number("rule")));
        }
        note += extra;
        if (lights > 0) note += "; " + std::string(lights * members == 1 ? "one light" : std::to_string(lights * members) + " lights");
        if (r.lean != 0) note += "; it leans";
        r.note = note;
    }
};

ObjectRecord make_thing(const CraftRecord& c, int role, int k, uint64_t seed, int attempt) { return Maker(c, role, k, seed, attempt).thing(); }

// ------------------------------------------------------------ repairing --

// Mends a thing where a hard limit says so: lower (for the reach and the shadow), narrower (for the ground), nearer its
// axis (for a part that touches nothing; and, if that does not help, a slab under the part for it to stand on).
void repair(ObjectRecord& r, const std::vector<ThingFault>& faults, int round) {
    bool lower = false, narrower = false, nearer = false;
    int loose = -1;  // the line of a part that touches nothing
    for (const ThingFault& f : faults) {
        lower = lower || f.what == ThingFault::reach || f.what == ThingFault::shadow;
        narrower = narrower || f.what == ThingFault::ground;
        nearer = nearer || f.what == ThingFault::touch;
        if (f.what == ThingFault::touch && loose < 0) loose = f.part;
    }
    const auto scale = [](ThingLine& l, const char* key, double by, double least) {
        if (l.has(key)) l.set(key, std::max(least, std::round(l.number(key) * by * 100) / 100));
    };
    bool moved = false;
    for (ThingLine& l : r.lines) {
        if (lower) {
            if (l.word == "part" || l.word == "hangs") scale(l, "tall", 0.85, 0.03), scale(l, "floats", 0.85, 0.02);
            if (l.word == "part" && l.kind == "ring") scale(l, "wide", 0.85, 0.12);
            if (l.word == "arm") scale(l, "rise", 0.85, 0.02), scale(l, "long", 0.85, 0.06);
        }
        if (narrower) {
            if (l.word == "part") scale(l, "wide", 0.85, 0.03), scale(l, "deep", 0.85, 0.03), scale(l, "top", 0.85, 0.0), scale(l, "aside", 0.5, 0.0);
            if (l.word == "group") scale(l, "spread", 0.85, 0.02);
        }
        if (nearer && l.word == "part" && l.has("aside")) l.set("aside", std::round(l.number("aside") * 50) / 100), moved = true;
    }
    if (nearer && r.lean != 0) r.lean = std::round(r.lean * 50) / 100, moved = true;
    if (narrower) r.lean = std::round(r.lean * 70) / 100;
    if (nearer && (!moved || round >= 2) && loose > 0 && loose < static_cast<int>(r.lines.size())) {
        const ThingLine& part = r.lines[static_cast<std::size_t>(loose)];
        ThingLine slab = make("part", "slab", "square", part.of.empty() ? "stone" : part.of);
        slab.set("wide", std::min(2.0, round2(std::max(0.1, part.number("wide")) + 0.04))), slab.set("tall", 0.05);
        r.lines.insert(r.lines.begin() + loose, slab);
    }
}

// What is left of a thing that no mending helps: its stack cut down from above, part by part, until it holds the
// limits; and if none does, a block of its first material.
ObjectRecord cut_down(ObjectRecord r) {
    for (;;) {
        std::size_t last = r.lines.size();
        int count = 0;
        for (std::size_t i = 0; i < r.lines.size(); ++i)
            if (r.lines[i].word == "part") last = i, ++count;
        if (count <= 1) break;
        r.lines.erase(r.lines.begin() + static_cast<std::ptrdiff_t>(last), r.lines.end());
        r.lean = 0;
        if (thing_faults(r).empty()) return r;
    }
    ThingLine block = make("part", "block", "", "stone");
    for (const ThingLine& l : r.lines)
        if (l.word == "part" && !l.of.empty()) {
            block.of = l.of;
            break;
        }
    block.set("wide", 0.4), block.set("tall", 0.4);
    r.lines = {block};
    r.lean = 0;
    r.note = "a block";
    return r;
}

struct Made {
    std::vector<ObjectRecord> things;
    CatalogueInfo info;
};

Made make_catalogue(const CraftRecord& c, uint64_t seed) {
    Made out;
    if (plain_craft(c)) return out;
    for (int role = 0; role < kThingRoles; ++role)
        for (int k = 0; k < kCatalogue[role]; ++k) {
            ObjectRecord thing;
            bool holds = false;
            for (int attempt = 0; attempt < 6 && !holds; ++attempt) {
                thing = make_thing(c, role, k, seed, attempt);
                std::vector<ThingFault> faults = thing_faults(thing);
                const std::string why = faults.empty() ? "" : thing.name + ": " + faults[0].why;
                for (int round = 0; round < 8 && !faults.empty(); ++round) {
                    repair(thing, faults, round);
                    faults = thing_faults(thing);
                }
                holds = faults.empty();
                if (holds && !why.empty()) ++out.info.repaired, out.info.why.push_back("repaired " + why);
                if (!holds) ++out.info.redrawn, out.info.why.push_back("drawn again " + why);
            }
            if (!holds) thing = cut_down(thing), out.info.why.push_back("cut down " + thing.name);
            out.things.push_back(std::move(thing));
        }
    return out;
}

const Made& made(const CraftRecord& craft, uint64_t seed) {
    static std::mutex lock;
    static std::map<std::string, std::unique_ptr<Made>> all;
    const std::string key = write_record(craft) + "#" + std::to_string(seed);
    {
        const std::lock_guard<std::mutex> hold(lock);
        const auto found = all.find(key);
        if (found != all.end()) return *found->second;
    }
    auto fresh = std::make_unique<Made>(make_catalogue(craft, seed));
    const std::lock_guard<std::mutex> hold(lock);
    auto& slot = all[key];
    if (!slot) slot = std::move(fresh);
    return *slot;
}

// ---------------------------------------------------------------- a craft --

// Weights on a few of the names: `most` of them at the most, each heavy or light.
Weights few(FeatureRng& rng, const std::vector<const char*>& names, int least, int most) {
    const int n = static_cast<int>(names.size()), want = std::min(n, least + rng.below(most - least + 1));
    std::vector<int> left;
    for (int i = 0; i < n; ++i) left.push_back(i);
    std::vector<std::pair<int, double>> taken;
    for (int i = 0; i < want; ++i) {
        const int at = rng.below(static_cast<int>(left.size()));
        const double heavy = rng.range(1.0, 5.0);
        taken.push_back({left[static_cast<std::size_t>(at)], std::round((i == 0 ? heavy + 2 : heavy) * 2) / 2});
        left.erase(left.begin() + at);
    }
    Weights out;
    for (int i = 0; i < n; ++i)
        for (const auto& [name, weight] : taken)
            if (name == i) out.push_back({names[static_cast<std::size_t>(i)], weight});
    return out;
}

const std::vector<const char*>& names_of(const char* word) {
    for (const CraftLineInfo& i : craft_lines())
        if (std::string_view(word) == i.word) return i.names;
    static const std::vector<const char*> none;
    return none;
}

std::string heaviest(const Weights& w, int nth = 0) {
    std::vector<std::pair<double, std::string>> by;
    for (const auto& [name, weight] : w) by.push_back({-weight, name});
    std::stable_sort(by.begin(), by.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    return nth < static_cast<int>(by.size()) ? by[static_cast<std::size_t>(nth)].second : std::string();
}

// A kind of part, a build, a foot or a cap, as a craft's note names them: in the plural.
std::string many(const std::string& name) {
    static const std::pair<const char*, const char*> kWords[] = {
        {"turned", "turned forms"}, {"legs", "legs"}, {"glass", "forms of glass that glow"}, {"jar", "jars"}, {"stand", "vessels on stands"}, {"pile", "piles"},
        {"hung", "vessels that hang"}, {"tub", "tubs"}, {"fire", "fires in bowls"}, {"cage", "lanterns"}, {"slot", "slots of light"}, {"band", "bands of light"},
        {"pane", "panes of light"}, {"board", "boards"}, {"banner", "banners"}, {"glyph", "steles"}, {"frieze", "totems"}, {"bare", "bare stones"}, {"spire", "spires"},
        {"forms", "stacks of forms"}, {"ring", "rings"}, {"hover", "forms that float"}, {"henge", "stones that stand together"}, {"head", "great heads on thin posts"},
        {"gate", "gates"}, {"steps", "steps"}, {"plinth", "plinths"}, {"trestle", "trestles"},
    };
    for (const auto& [word, words] : kWords)
        if (name == word) return words;
    return name + "s";
}

// The heaviest two of a craft's weights, in words: "jars and tubs".
std::string two_of(const Weights& w) {
    const std::string first = heaviest(w), second = heaviest(w, 1);
    if (first.empty()) return "";
    return many(first) + (second.empty() ? "" : " and " + many(second));
}

// A craft in words: what it builds of, how, and what its things are.
std::string craft_words(const CraftRecord& c) {
    const std::string build = c.slender < 0.25 ? "squat" : c.slender > 0.8 ? "thin" : c.slender > 0.55 ? "slender" : "sturdy";
    const std::string size = c.size < 0.25 ? "small, " : c.size > 0.75 ? "large, " : "";
    std::string s = size + build + " things of " + heaviest(c.materials) + (c.materials.size() > 1 ? " and " + heaviest(c.materials, 1) : "") + ": " + two_of(c.parts);
    if (heaviest(c.feet) != "none" && !heaviest(c.feet).empty()) s += " on " + many(heaviest(c.feet));
    if (heaviest(c.caps) != "none" && !heaviest(c.caps).empty()) s += " under " + many(heaviest(c.caps));
    s += "; " + two_of(c.containers) + "; " + two_of(c.lights) + " (" + heaviest(c.glows) + ")" + "; " + two_of(c.markers) + "; " + two_of(c.monuments);
    s += "; rule " + std::to_string(c.rule) + (c.free ? ", not mirrored" : "");
    if (c.groups_hi > 1) s += "; in groups of up to " + std::to_string(c.groups_hi);
    if (c.lamps_hi > 1) s += "; up to " + std::to_string(c.lamps_hi) + " lights";
    if (c.lit >= 0.3) s += "; things that glow";
    if (c.lean > 0) s += "; leaning";
    if (c.aside > 0) s += "; stepped aside";
    if (c.floats > 0) s += "; floating";
    return s;
}

}  // namespace

CraftRecord generate_craft(uint64_t seed) {
    FeatureRng rng(seed, salt("craft"));
    CraftRecord c;
    c.name = generated_name(seed);
    c.materials = few(rng, names_of("materials"), 1, 3);
    c.parts = few(rng, names_of("parts"), 2, 5);
    c.feet = few(rng, names_of("feet"), 1, 3);
    c.caps = few(rng, names_of("caps"), 1, 3);
    c.lights = few(rng, names_of("lights"), 1, 3);
    c.glows = few(rng, names_of("glows"), 1, 2);
    c.arms = few(rng, names_of("arms"), 1, 2);
    c.layouts = few(rng, names_of("layouts"), 1, 2);
    c.containers = few(rng, names_of("containers"), 1, 4);
    c.markers = few(rng, names_of("markers"), 1, 3);
    c.monuments = few(rng, names_of("monuments"), 1, 3);
    c.panels = few(rng, names_of("panels"), 1, 2);
    c.lugs = few(rng, names_of("lugs"), 1, 2);
    // the curve of what it turns, over all it can be
    c.foot = between(rng, 0.12, 1.0);
    c.belly = between(rng, 0.0, 1.0);
    c.neck = between(rng, 0.08, 1.0);
    c.lip = between(rng, 0.0, 1.0);
    const double waist = between(rng, 0.2, 0.8);
    c.waist = rng.chance(0.3) ? waist : 0;
    c.shoulder = between(rng, 0.0, 1.0);
    c.slender = between(rng, 0.0, 1.0);
    c.size = between(rng, 0.0, 1.0);
    c.stack_lo = 1 + rng.below(4);
    c.stack_hi = std::min(9, c.stack_lo + rng.below(6));
    c.bands_lo = rng.below(3);
    c.bands_hi = std::min(6, c.bands_lo + rng.below(4));
    // (one of a thing as a rule; else up to so many, or always so many: the habit of a people)
    const int groups = 2 + rng.below(6), lamps = 2 + rng.below(6);
    c.groups_hi = rng.chance(0.55) ? groups : 1;
    c.groups_lo = rng.chance(0.3) ? c.groups_hi : 1;
    c.lamps_hi = rng.chance(0.55) ? lamps : 1;
    c.lamps_lo = rng.chance(0.3) ? c.lamps_hi : 1;
    const double studs = between(rng, 0.1, 0.8);
    c.studs = rng.chance(0.6) ? studs : 0;
    c.hollow = between(rng, 0.0, 1.0);
    const double pattern = between(rng, 0.2, 1.0);
    c.pattern = rng.chance(0.5) ? pattern : 0;
    const double lit = between(rng, 0.15, 0.9);
    c.lit = rng.chance(0.4) ? lit : 0;
    static const int kRules[14] = {30, 54, 60, 90, 110, 150, 22, 45, 73, 102, 105, 126, 182, 18};
    const int any = rng.below(256);
    c.rule = rng.chance(0.6) ? kRules[rng.below(14)] : any;
    c.free = rng.chance(0.4);
    for (int role = 0; role < kThingRoles; ++role)
        if (rng.chance(0.5)) c.frieze_on.push_back(role_name(role));
    const double lean = between(rng, 0.05, 0.35), aside = between(rng, 0.1, 0.7), floats = between(rng, 0.15, 0.8);
    c.lean = rng.chance(0.35) ? lean : 0;
    c.aside = rng.chance(0.35) ? aside : 0;
    c.floats = rng.chance(0.25) ? floats : 0;
    const std::vector<const char*>& paints = thing_paints();
    const int first = rng.below(static_cast<int>(paints.size())), step = 1 + rng.below(static_cast<int>(paints.size()) - 1);
    c.paint = paints[static_cast<std::size_t>(first)];
    c.trim = paints[static_cast<std::size_t>((first + step) % static_cast<int>(paints.size()))];
    c.note = craft_words(c);
    return c;
}

const CraftRecord& generated_craft(uint64_t seed) {
    static std::mutex lock;
    static std::map<uint64_t, std::unique_ptr<CraftRecord>> all;
    const std::lock_guard<std::mutex> hold(lock);
    auto& slot = all[seed];
    if (!slot) slot = std::make_unique<CraftRecord>(generate_craft(seed));
    return *slot;
}

const std::vector<ObjectRecord>& catalogue(const CraftRecord& craft, uint64_t seed) { return made(craft, seed).things; }

const CatalogueInfo& catalogue_info(const CraftRecord& craft, uint64_t seed) { return made(craft, seed).info; }

const ObjectRecord* catalogue_thing(const CraftRecord& craft, uint64_t seed, int role, int k) {
    if (role < 0 || role >= kThingRoles || k < 1 || k > kCatalogue[role]) return nullptr;
    const std::vector<ObjectRecord>& all = catalogue(craft, seed);
    int at = k - 1;
    for (int before = 0; before < role; ++before) at += kCatalogue[before];
    return at < static_cast<int>(all.size()) ? &all[static_cast<std::size_t>(at)] : nullptr;
}

}  // namespace spritegen::tiles
