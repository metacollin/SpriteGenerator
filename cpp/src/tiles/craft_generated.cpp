// Tile generator: what a craft makes (see craft.hpp): the catalogue of a
// craft for a seed, the craft of a seed, and how a craft leans toward a
// world's leanings (see leanings.hpp).
//
// A thing of a catalogue is drawn from its craft: a build of its role by the
// craft's weights, a foot, bodies and a cap of the craft's kinds of part, their
// sizes by how slender and how large the craft builds, their dress by its
// lines; then what the craft adds to any thing: arms (that bend, curl, branch
// and end in tips) with what hangs from them, more stacks on one base, forks,
// joins, motion, and dress of every kind. The things of one role start from
// different builds and kinds of part, so that they differ in build and not in
// size alone. Nothing is drawn again for how it looks: only the hard limits
// of thing_faults() are measured, and a thing that fails one is mended (made
// smaller, set back on its axis, given a slab to stand on, its plant
// smaller) or, if that does not help, drawn again from a fork of the seed.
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
#include "spritegen/tiles/flora.hpp"
#include "spritegen/tiles/objects.hpp"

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
double weight_of(const Weights& w, const std::string& name) {
    for (const auto& [n, v] : w)
        if (n == name) return v;
    return 0;
}

ThingLine make(std::string word, std::string kind, std::string form = "", std::string of = "") {
    ThingLine l;
    l.word = std::move(word), l.kind = std::move(kind), l.of = std::move(of);
    if (const ThingLineInfo* info = find_thing_line(l.word, l.kind))
        if (!info->forms.empty() && form != info->forms[0]) l.form = std::move(form);
    return l;
}

// ------------------------------------------------------------- leanings --

// The place of an option on the axes of the leanings (round, tall, heavy, ornate, order, glow): from 0 to 1, or below
// 0 where it has none.
struct Profile {
    double a[6] = {-1, -1, -1, -1, -1, -1};
};
enum Axis { kRound, kTall, kHeavy, kOrnate, kOrder, kGlow };

Profile prof(std::initializer_list<std::pair<Axis, double>> places) {
    Profile p;
    for (const auto& [axis, v] : places) p.a[axis] = v;
    return p;
}

double axis_of(const Leanings& l, int a) {
    switch (a) {
        case kRound: return l.round;
        case kTall: return l.tall;
        case kHeavy: return l.heavy;
        case kOrnate: return l.ornate;
        case kOrder: return l.order;
        default: return l.glow;
    }
}

using Profiles = std::vector<std::pair<const char*, Profile>>;

// The profiles of the options of the choices of a craft: every option that has a place on an axis has it here; an
// option that is not here leans nowhere.
const std::map<std::string, Profile>& profiles() {
    static const std::map<std::string, Profile> all = [] {
        std::map<std::string, Profile> p;
        const auto set = [&](const char* choice, const Profiles& list) {
            for (const auto& [name, pr] : list) p[std::string(choice) + "/" + name] = pr;
        };
        set("materials", {{"boards", prof({{kHeavy, 0.35}, {kRound, 0.2}})}, {"staves", prof({{kHeavy, 0.4}, {kRound, 0.7}})}, {"wicker", prof({{kHeavy, 0.1}, {kOrnate, 0.6}, {kOrder, 0.4}})},
                          {"clay", prof({{kHeavy, 0.7}, {kRound, 0.9}})}, {"stone", prof({{kHeavy, 1}, {kOrnate, 0.2}})}, {"masonry", prof({{kHeavy, 1}, {kRound, 0}, {kOrder, 0.9}})},
                          {"iron", prof({{kHeavy, 0.6}, {kOrnate, 0.3}})}, {"plates", prof({{kHeavy, 0.8}, {kRound, 0.1}, {kOrder, 0.8}})}, {"copper", prof({{kRound, 0.8}, {kOrnate, 0.7}})},
                          {"brass", prof({{kOrnate, 0.9}, {kRound, 0.7}})}, {"glass", prof({{kHeavy, 0}, {kGlow, 0.8}, {kRound, 0.7}})}, {"cloth", prof({{kHeavy, 0}, {kOrnate, 0.6}})},
                          {"plaster", prof({{kHeavy, 0.6}, {kOrnate, 0.1}})}, {"brick", prof({{kHeavy, 0.9}, {kRound, 0}, {kOrder, 1}})}, {"slate", prof({{kRound, 0}, {kOrder, 0.8}})},
                          {"thatch", prof({{kHeavy, 0.2}, {kOrder, 0.2}, {kRound, 0.5}, {kGlow, 0.1}})}, {"leaf", prof({{kHeavy, 0.2}, {kOrder, 0.1}, {kRound, 0.7}, {kOrnate, 0.5}, {kGlow, 0.3}})}, {"bloom", prof({{kOrnate, 0.9}, {kHeavy, 0.2}, {kRound, 0.8}, {kGlow, 0.2}})},
                          {"moss", prof({{kOrder, 0.1}, {kHeavy, 0.6}, {kRound, 0.8}, {kGlow, 0.1}})}, {"snow", prof({{kRound, 0.8}})}, {"ice", prof({{kRound, 0}, {kGlow, 0.6}, {kOrnate, 0.2}})},
                          {"tin", prof({{kHeavy, 0.2}, {kRound, 0.2}, {kOrnate, 0.1}, {kGlow, 0.5}})}, {"rust", prof({{kOrder, 0.2}})}, {"verdigris", prof({{kOrnate, 0.7}})},
                          {"soot", prof({{kOrnate, 0}, {kHeavy, 0.7}})}, {"hull", prof({{kRound, 0.3}, {kOrder, 1}, {kOrnate, 0.1}})}, {"hazard", prof({{kOrnate, 0.5}, {kOrder, 0.8}})},
                          {"sack", prof({{kHeavy, 0.4}, {kRound, 0.8}})}, {"sky", prof({{kGlow, 0.6}, {kHeavy, 0}, {kRound, 0.3}})}, {"steel", prof({{kRound, 0.2}, {kOrnate, 0.2}, {kGlow, 0.5}})},
                          {"bone", prof({{kRound, 0.8}, {kOrnate, 0.7}, {kHeavy, 0.3}})}, {"water", prof({{kRound, 0.9}, {kGlow, 0.3}})}});
        set("parts", {{"block", prof({{kRound, 0}, {kHeavy, 0.8}, {kOrder, 0.8}})}, {"slab", prof({{kRound, 0.1}, {kTall, 0}, {kHeavy, 0.6}})},
                      {"drum", prof({{kRound, 1}, {kHeavy, 0.8}})}, {"turned", prof({{kRound, 1}, {kOrnate, 0.6}})}, {"taper", prof({{kRound, 0.2}, {kTall, 0.7}})},
                      {"cap", prof({{kRound, 0.8}, {kOrnate, 0.5}})}, {"post", prof({{kTall, 1}, {kHeavy, 0}})}, {"legs", prof({{kHeavy, 0}, {kTall, 0.6}})},
                      {"cage", prof({{kHeavy, 0}, {kOrnate, 0.6}, {kGlow, 0.6}})}, {"frame", prof({{kHeavy, 0}, {kRound, 0.2}, {kOrder, 0.9}})},
                      {"ring", prof({{kRound, 1}, {kHeavy, 0.3}, {kOrder, 0.8}})}, {"board", prof({{kRound, 0}, {kHeavy, 0.2}})}, {"banner", prof({{kHeavy, 0}, {kTall, 0.8}, {kOrnate, 0.6}})},
                      {"wheel", prof({{kRound, 1}, {kOrder, 1}})}, {"basin", prof({{kRound, 0.9}, {kHeavy, 0.7}, {kTall, 0}})}, {"lying", prof({{kRound, 1}, {kTall, 0}, {kHeavy, 0.8}})},
                      {"horn", prof({{kRound, 0.8}, {kOrnate, 0.8}, {kOrder, 0.2}})}, {"tusk", prof({{kRound, 0.7}, {kTall, 0.8}, {kOrder, 0.3}})},
                      {"bone", prof({{kRound, 0.6}, {kHeavy, 0.2}, {kOrnate, 0.6}})}, {"shell", prof({{kRound, 1}, {kOrnate, 1}})},
                      {"crystal", prof({{kRound, 0}, {kTall, 0.8}, {kGlow, 0.8}})}, {"coil", prof({{kRound, 1}, {kHeavy, 0}, {kOrnate, 0.8}})},
                      {"net", prof({{kHeavy, 0}, {kOrnate, 0.7}})}, {"sail", prof({{kHeavy, 0}, {kTall, 0.8}})}, {"awning", prof({{kHeavy, 0.2}, {kRound, 0.2}, {kOrnate, 0.6}})},
                      {"plate", prof({{kRound, 0.5}, {kOrnate, 0.9}})}, {"pile", prof({{kHeavy, 0.9}, {kOrder, 0.2}, {kTall, 0}})}, {"flame", prof({{kGlow, 1}, {kHeavy, 0}})},
                      {"spark", prof({{kGlow, 1}, {kHeavy, 0}, {kOrnate, 0.7}})}, {"orb", prof({{kRound, 1}, {kGlow, 0.7}})}, {"dish", prof({{kRound, 0.9}, {kHeavy, 0.2}})},
                      {"desk", prof({{kRound, 0}, {kOrder, 1}, {kGlow, 0.6}})}});
        set("feet", {{"none", prof({{kHeavy, 0.4}, {kOrnate, 0}})}, {"plinth", prof({{kHeavy, 0.8}, {kRound, 0}})}, {"steps", prof({{kHeavy, 1}, {kOrder, 1}, {kRound, 0}})},
                     {"legs", prof({{kHeavy, 0}, {kTall, 0.7}})}, {"trestle", prof({{kHeavy, 0.2}, {kRound, 0}})}, {"drum", prof({{kRound, 1}, {kHeavy, 0.7}})},
                     {"wheels", prof({{kRound, 1}, {kHeavy, 0.3}})}});
        set("caps", {{"none", prof({{kOrnate, 0}})}, {"lid", prof({{kOrnate, 0.3}, {kRound, 0.4}})}, {"dome", prof({{kRound, 1}})}, {"cone", prof({{kRound, 0.6}, {kTall, 0.8}})},
                     {"pyramid", prof({{kRound, 0}, {kOrder, 1}})}, {"finial", prof({{kOrnate, 1}, {kTall, 0.8}, {kRound, 0.8}})}, {"vault", prof({{kRound, 0.7}, {kHeavy, 0.7}})},
                     {"crystal", prof({{kRound, 0}, {kGlow, 0.8}})}, {"orb", prof({{kRound, 1}, {kGlow, 0.6}})}, {"flame", prof({{kGlow, 1}})}});
        set("arms", {{"none", prof({{kOrnate, 0}, {kOrder, 0.7}})}, {"straight", prof({{kOrder, 1}, {kRound, 0}})}, {"bracket", prof({{kRound, 0}, {kOrnate, 0.4}})},
                     {"crook", prof({{kRound, 1}, {kOrnate, 0.6}})}, {"bend", prof({{kRound, 0.3}, {kOrder, 0.3}, {kOrnate, 0.6}})}, {"curl", prof({{kRound, 1}, {kOrnate, 1}})}});
        set("tips", {{"none", prof({{kOrnate, 0}})}, {"hook", prof({{kRound, 0.8}, {kOrnate, 0.5}})}, {"fork", prof({{kRound, 0}, {kOrnate, 0.6}})},
                     {"ring", prof({{kRound, 1}, {kOrnate, 0.7}})}, {"knob", prof({{kRound, 1}, {kHeavy, 0.7}})}, {"claw", prof({{kOrder, 0}, {kOrnate, 0.8}})}});
        set("layouts", {{"row", prof({{kOrder, 1}})}, {"ring", prof({{kOrder, 1}, {kRound, 1}})}, {"cluster", prof({{kOrder, 0}})}, {"grid", prof({{kOrder, 1}, {kRound, 0}})},
                        {"spiral", prof({{kOrder, 0.6}, {kRound, 1}, {kOrnate, 0.6}})}, {"cells", prof({{kOrder, 0.3}, {kOrnate, 0.7}})}});
        set("forks", {{"none", prof({{kOrnate, 0.3}})}, {"row", prof({{kOrder, 1}, {kOrnate, 0.7}})}, {"ring", prof({{kOrder, 1}, {kRound, 1}, {kOrnate, 0.7}})}});
        set("joins", {{"none", prof({{kOrnate, 0.2}})}, {"beam", prof({{kRound, 0}, {kHeavy, 0.6}, {kOrder, 1}})}, {"arch", prof({{kRound, 1}, {kHeavy, 0.7}, {kOrder, 1}})},
                      {"chain", prof({{kHeavy, 0.3}, {kOrnate, 0.7}})}, {"cloth", prof({{kHeavy, 0}, {kOrnate, 0.6}})}, {"rope", prof({{kHeavy, 0}, {kOrder, 0.3}})},
                      {"net", prof({{kHeavy, 0}, {kOrnate, 0.6}})}, {"board", prof({{kRound, 0}, {kHeavy, 0.5}})}});
        set("motions", {{"none", prof({{kGlow, 0.3}})}, {"turn", prof({{kRound, 1}, {kOrder, 1}})}, {"bob", prof({{kHeavy, 0}, {kOrder, 0.3}})},
                        {"swing", prof({{kHeavy, 0}, {kOrder, 0.3}})}, {"flicker", prof({{kGlow, 1}, {kOrder, 0}})}, {"pulse", prof({{kGlow, 1}, {kOrder, 1}})},
                        {"drip", prof({{kHeavy, 0.3}})}, {"pour", prof({{kHeavy, 0.6}})}, {"smoke", prof({{kHeavy, 1}, {kGlow, 0.4}})}, {"steam", prof({{kHeavy, 0.8}})},
                        {"wave", prof({{kHeavy, 0}, {kOrder, 0}})}, {"arcs", prof({{kGlow, 1}, {kOrder, 0}})}});
        set("liquids", {{"water", prof({{kGlow, 0.2}, {kRound, 0.8}})}, {"lamp", prof({{kGlow, 1}})}, {"bulb", prof({{kGlow, 1}})}, {"cyan", prof({{kGlow, 1}})},
                        {"amber", prof({{kGlow, 1}})}, {"lime", prof({{kGlow, 1}})}, {"crimson", prof({{kGlow, 1}})}});
        set("patterns", {{"rule", prof({{kOrder, 1}})}, {"life", prof({{kOrder, 0}, {kOrnate, 0.8}})}, {"cyclic", prof({{kOrder, 0.5}, {kOrnate, 1}, {kRound, 0.7}})}});
        set("panels", {{"none", prof({{kOrnate, 0}})}, {"panel", prof({{kOrder, 1}, {kOrnate, 0.5}, {kRound, 0}})}, {"louvres", prof({{kOrder, 1}, {kOrnate, 0.6}})},
                       {"hatch", prof({{kOrnate, 0.3}})}, {"seam", prof({{kOrder, 1}, {kOrnate, 0.3}})}, {"battens", prof({{kRound, 0}, {kOrnate, 0.5}})},
                       {"straps", prof({{kHeavy, 0.8}, {kOrnate, 0.5}})}});
        set("lugs", {{"none", prof({{kOrnate, 0}})}, {"lug", prof({{kRound, 0}, {kOrnate, 0.4}})}, {"handle", prof({{kRound, 1}, {kOrnate, 0.6}})}, {"ring", prof({{kRound, 1}, {kOrnate, 0.8}})}});
        set("volumes", {{"box", prof({{kRound, 0}})}, {"upright", prof({{kRound, 1}, {kTall, 1}})}, {"lying", prof({{kRound, 1}, {kTall, 0}, {kHeavy, 0.8}})}});
        set("tops", {{"none", prof({{kOrnate, 0}})}, {"dome", prof({{kRound, 1}})}, {"cone", prof({{kRound, 0.6}, {kTall, 0.8}})}, {"hopper", prof({{kRound, 0.7}, {kHeavy, 0.7}})},
                     {"housing", prof({{kRound, 0}, {kHeavy, 0.6}})}, {"stack", prof({{kTall, 1}, {kHeavy, 0.2}})}, {"dish", prof({{kRound, 1}, {kOrnate, 0.6}})},
                     {"wheel", prof({{kRound, 1}, {kOrder, 1}})}});
        set("containers", {{"jar", prof({{kRound, 1}})}, {"stand", prof({{kHeavy, 0.2}, {kTall, 0.7}})}, {"pile", prof({{kHeavy, 0.8}, {kOrder, 0.3}})},
                           {"hung", prof({{kHeavy, 0.1}, {kOrnate, 0.5}})}, {"tub", prof({{kRound, 1}, {kTall, 0}})}, {"crate", prof({{kRound, 0}, {kOrder, 1}})},
                           {"barrel", prof({{kRound, 1}, {kHeavy, 0.6}})}, {"goods", prof({{kOrder, 0.1}, {kHeavy, 0.7}})}, {"basin", prof({{kRound, 1}, {kTall, 0}})},
                           {"chest", prof({{kRound, 0.3}, {kOrnate, 0.8}})}, {"amphora", prof({{kRound, 1}, {kTall, 0.9}, {kOrnate, 0.6}})},
                           {"cauldron", prof({{kRound, 1}, {kHeavy, 0.8}, {kGlow, 0.5}})}, {"rack", prof({{kOrder, 1}, {kHeavy, 0.2}})}, {"pot", prof({{kRound, 0.8}, {kOrnate, 0.6}})},
                           {"nest", prof({{kOrder, 0}, {kOrnate, 0.8}})}, {"shelf", prof({{kOrder, 1}, {kRound, 0}})}, {"made", prof({{kOrder, 0.6}})}});
        set("lights", {{"fire", prof({{kGlow, 0.8}, {kOrder, 0.3}})}, {"cage", prof({{kHeavy, 0.2}, {kOrnate, 0.6}})}, {"slot", prof({{kRound, 0}, {kOrder, 1}, {kTall, 0.8}})},
                       {"band", prof({{kRound, 1}, {kOrder, 0.8}})}, {"glass", prof({{kRound, 0.8}, {kGlow, 1}})}, {"pane", prof({{kRound, 0}, {kOrder, 0.8}})},
                       {"orb", prof({{kRound, 1}, {kGlow, 1}})}, {"crystal", prof({{kRound, 0}, {kGlow, 1}, {kTall, 0.8}})}, {"candles", prof({{kOrder, 1}, {kOrnate, 0.8}})},
                       {"chandelier", prof({{kOrnate, 1}, {kHeavy, 0.3}})}, {"torch", prof({{kTall, 1}, {kHeavy, 0}})}, {"string", prof({{kOrder, 0.7}, {kHeavy, 0}})},
                       {"lamp", prof({{kOrder, 0.7}})}, {"beacon", prof({{kGlow, 1}, {kHeavy, 0.7}})}, {"made", prof({{kOrder, 0.6}})}});
        set("markers", {{"board", prof({{kRound, 0}, {kOrder, 0.8}})}, {"banner", prof({{kHeavy, 0}, {kOrnate, 0.6}})}, {"glyph", prof({{kOrnate, 0.8}, {kRound, 0}})},
                        {"frieze", prof({{kOrnate, 1}, {kTall, 0.8}})}, {"bare", prof({{kOrnate, 0}, {kHeavy, 1}})}, {"flags", prof({{kHeavy, 0}, {kOrnate, 0.7}})},
                        {"mask", prof({{kOrnate, 1}, {kOrder, 0.4}})}, {"wheel", prof({{kRound, 1}, {kOrder, 1}})}, {"signpost", prof({{kOrder, 0.3}, {kHeavy, 0.1}})},
                        {"bones", prof({{kOrder, 0}, {kOrnate, 0.6}})}, {"shrine", prof({{kOrnate, 0.9}, {kHeavy, 0.6}})}, {"horns", prof({{kRound, 0.8}, {kOrnate, 0.8}})},
                        {"sign", prof({{kOrder, 1}, {kRound, 0}})}, {"made", prof({{kOrder, 0.6}})}});
        set("monuments", {{"spire", prof({{kTall, 1}, {kOrder, 1}})}, {"forms", prof({{kOrnate, 0.6}})}, {"ring", prof({{kRound, 1}, {kOrder, 0.8}})},
                          {"hover", prof({{kHeavy, 0.5}, {kOrder, 0.2}, {kGlow, 0.5}})}, {"henge", prof({{kHeavy, 1}, {kOrnate, 0}})}, {"head", prof({{kTall, 0.8}, {kHeavy, 0.4}})},
                          {"gate", prof({{kOrder, 1}, {kRound, 0}})}, {"urn", prof({{kRound, 1}, {kHeavy, 0.8}})}, {"fountain", prof({{kRound, 0.8}, {kOrnate, 0.7}})},
                          {"kiln", prof({{kRound, 0.9}, {kHeavy, 1}, {kGlow, 0.6}})}, {"boulder", prof({{kHeavy, 1}, {kOrder, 0}})}, {"colossus", prof({{kHeavy, 1}, {kTall, 1}})},
                          {"arch", prof({{kRound, 1}, {kOrder, 1}})}, {"orrery", prof({{kRound, 1}, {kOrnate, 1}, {kGlow, 0.6}})}, {"tree", prof({{kOrder, 0.2}, {kOrnate, 0.9}, {kTall, 0.8}})}});
        set("machinery", {{"grammar", prof({{kOrder, 0.8}})}, {"engine", prof({{kRound, 0.8}, {kHeavy, 0.8}})}, {"mill", prof({{kRound, 0.9}, {kTall, 0.9}})},
                          {"press", prof({{kHeavy, 1}, {kRound, 0}})}, {"pump", prof({{kHeavy, 0.6}})}, {"crane", prof({{kTall, 1}, {kHeavy, 0}})},
                          {"loom", prof({{kHeavy, 0}, {kOrnate, 0.8}})}, {"drill", prof({{kTall, 0.9}, {kRound, 0.5}})}, {"made", prof({{kOrder, 0.9}})}});
        set("vessels", {{"boiler", prof({{kRound, 0.8}, {kHeavy, 0.9}})}, {"tank", prof({{kRound, 1}, {kTall, 0.9}})}, {"vat", prof({{kRound, 1}, {kTall, 0}})},
                        {"still", prof({{kOrnate, 0.9}, {kRound, 0.8}})}, {"cistern", prof({{kRound, 0}, {kHeavy, 1}})}, {"kettle", prof({{kRound, 1}, {kGlow, 0.6}})},
                        {"made", prof({{kOrder, 0.8}})}});
        set("instruments", {{"console", prof({{kRound, 0}, {kGlow, 0.8}})}, {"rack", prof({{kOrder, 1}, {kGlow, 0.8}})}, {"antenna", prof({{kTall, 1}, {kHeavy, 0}})},
                            {"coil", prof({{kRound, 1}, {kGlow, 0.9}})}, {"orrery", prof({{kRound, 1}, {kOrnate, 1}})}, {"dial", prof({{kRound, 0.9}, {kOrder, 1}})},
                            {"lens", prof({{kRound, 1}, {kGlow, 0.7}})}, {"beacon", prof({{kGlow, 1}, {kTall, 0.8}})}, {"made", prof({{kOrder, 0.8}})}});
        set("carts", {{"cart", prof({{kRound, 0.7}})}, {"stall", prof({{kOrnate, 0.8}, {kHeavy, 0.2}})}, {"barrow", prof({{kHeavy, 0.3}})}, {"wagon", prof({{kHeavy, 0.8}})},
                      {"sledge", prof({{kRound, 0}, {kTall, 0}})}, {"litter", prof({{kOrnate, 0.8}, {kTall, 0.6}})}});
        return p;
    }();
    return all;
}

// What leans a draw toward the leanings: weights multiplied by exp(4 pull (closeness - 0.5)), places pushed by 0.8 pull.
struct Lean {
    Leanings l;
    bool on() const { return l.pull > 0; }
    double scaled(const std::string& choice, const std::string& name, double w) const {
        if (!on()) return w;
        const auto& all = profiles();
        const auto found = all.find(choice + "/" + name);
        if (found == all.end()) return w;
        double close = 0;
        int axes = 0;
        for (int a = 0; a < 6; ++a)
            if (found->second.a[a] >= 0) close += 1 - std::fabs(found->second.a[a] - axis_of(l, a)), ++axes;
        if (axes == 0) return w;
        close /= axes;
        // exp(x), as detmath has it: 2 to the power x / ln 2
        return w * detmath::exp2(4 * l.pull * (close - 0.5) * 1.4426950408889634);
    }
    Weights weigh(const std::string& choice, Weights w) const {
        if (!on()) return w;
        for (auto& kv : w) kv.second = scaled(choice, kv.first, kv.second);
        return w;
    }
    // a place u (0 to 1) on an axis, or against it
    double place(double u, int axis, bool against = false) const {
        if (!on()) return u;
        const double want = against ? 1 - axis_of(l, axis) : axis_of(l, axis);
        return u + 0.8 * l.pull * (want - u);
    }
};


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
    if (k == "cap" || k == "horn" || k == "tusk" || k == "crystal" || k == "orb" || k == "flame" || k == "spark" || k == "shell" || k == "dish" || k == "sail" || k == "plate") return 0;
    if (k == "legs") return l.form == "trestle" ? w : l.number("top");
    if (k == "ring" || k == "wheel") return l.kind == "wheel" && l.number("flat") > 0 ? w : 0.1;
    if (k == "pile") return l.number("size");
    if (k == "net") return 0.06;
    if (k == "bone") return l.form == "lying" ? l.number("tall") : w * 0.5;
    return w;
}

double foot_span(const ThingLine& l) {
    if (l.kind == "turned") return l.number("wide") * (l.number("belly") > 0 ? l.number("foot") : 1.0);
    if (l.kind == "ring" || (l.kind == "wheel" && l.number("flat") == 0) || l.kind == "orb" || l.kind == "spark" || l.kind == "flame" || l.kind == "plate" || l.kind == "shell") return 0.1;
    if (l.kind == "horn" || l.kind == "tusk" || l.kind == "crystal" || l.kind == "dish") return l.number("wide") * 0.5;
    return l.number("wide");
}

bool stands_on_feet(const ThingLine& l) { return l.kind == "frame" || l.kind == "legs" || l.kind == "awning"; }

double height_of(const ThingLine& l) { return part_height(l); }

// Does the top of a part carry feet that stand apart (legs, the posts of a frame), `span` metres from one to the
// other? (A plate that wide and that deep does.)
bool carries_feet(const ThingLine& l, double span) {
    const std::string& k = l.kind;
    if (k == "slab" || k == "drum" || k == "cage" || k == "basin" || k == "desk") return l.number("wide") + 0.02 >= span;
    if (k == "block") return l.number("wide") + 0.02 >= span && (l.number("deep") <= 0 || l.number("deep") + 0.02 >= span);
    // (what narrows to its top carries them with a pixel of the smallest tiles to spare)
    if (k == "turned" || k == "taper") return top_width(l) >= span + 0.08;
    return false;
}

bool round_part(const ThingLine& l) {
    const std::string& k = l.kind;
    return k == "drum" || k == "turned" || k == "cap" || (k == "slab" && l.form == "round") || (k == "taper" && l.form.empty()) || (k == "cage" && l.form.empty()) ||
           (k == "post" && l.form.empty()) || k == "basin" || k == "orb" || k == "coil";
}

bool hollow_able(const ThingLine& l) { return l.kind == "drum" || l.kind == "turned" || (l.kind == "taper" && l.form.empty()); }

// --------------------------------------------------------------- a thing --

// What a kind of part serves for (in the order of part_kinds()): any place in a stack; to hold something; a pillar; a
// pole; a bowl; a head on a pole; a stone among stones. A craft's weights of its kinds are multiplied by these, and a
// kind that the craft does not name serves a little, so that every role finds a part that suits it in every craft.
enum Purpose { kAny, kHolder, kPillar, kPole, kBowl, kHead, kStone, kPurposes };
constexpr int kKinds = 32;
const double kServes[kPurposes][kKinds] = {
    // block slab drum turned taper cap post legs cage frame ring board banner wheel basin lying horn tusk bone shell crystal coil net sail awning plate pile flame spark orb dish desk
    {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0.6, 0.6, 0.4, 1, 1, 0.5, 0.4, 1, 0.8, 0.8},
    {1, 0.1, 1, 1, 0.7, 0.25, 0.02, 0, 0.5, 0, 0.03, 0.02, 0.01, 0.05, 1, 0.6, 0.05, 0.02, 0.02, 0.4, 0.1, 0.2, 0.1, 0, 0.3, 0.05, 0.5, 0, 0, 0.3, 0.3, 0.4},
    {1, 0.05, 1, 0.8, 1, 0.1, 0.3, 0, 0.3, 0, 0.05, 0.05, 0, 0.1, 0.2, 0.4, 0.3, 0.2, 0.4, 0.2, 0.8, 0.6, 0.1, 0.1, 0, 0.3, 0.2, 0, 0, 0.3, 0, 0.3},
    {0.15, 0, 0.2, 0.25, 0.3, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0.05, 0.6, 0.8, 0.8, 0, 0.5, 0.5, 0, 0.1, 0, 0, 0, 0, 0, 0, 0, 0},
    {0.3, 0.2, 1, 1, 0.8, 0, 0.03, 0, 0.3, 0, 0, 0, 0, 0.2, 1, 0.3, 0, 0, 0, 0.6, 0, 0.2, 0, 0, 0.2, 0.2, 0.6, 0.5, 0, 0.3, 1, 0.3},
    {1, 0.3, 1, 1, 1, 1, 0, 0, 1, 0.2, 1, 0.5, 0.2, 1, 0.5, 0.6, 1, 0.8, 0.6, 1, 1, 0.8, 0.3, 0.6, 0.5, 1, 0.5, 0.8, 0.8, 1, 0.8, 0.3},
    {1, 0.5, 0.7, 0.6, 1, 0.3, 0.6, 0.05, 0.1, 0.2, 0.3, 0.2, 0.05, 0.3, 0.3, 0.6, 0.6, 0.5, 0.5, 0.8, 1, 0.2, 0, 0, 0, 0.4, 1, 0, 0, 1, 0, 0.3},
};

struct Part {
    ThingLine line;
    std::vector<ThingLine> pre;    // what comes before it: the `stack` it starts
    std::vector<ThingLine> dress;  // its dress, its arms with what hangs from them, what it holds, its motion
    std::vector<ThingLine> post;   // what comes after its dress: a fork, a join and what hangs from it
    bool body = false;             // a part that the craft dresses
    bool fresh = false;            // it starts a stack, or stands on a fork: it stands where it is
};

std::string article(const std::string& word) { return (std::string("aeiou").find(word[0]) == std::string::npos ? "a " : "an ") + word; }

std::string part_word(const ThingLine& l) {
    if (l.kind == "cap") return l.form.empty() ? "dome" : l.form;
    if (l.kind == "taper") return l.form == "pyramid" ? (l.number("top") > l.number("wide") ? "hopper" : "tapering pier") : (l.number("top") > l.number("wide") ? "funnel" : "cone");
    if (l.kind == "turned") return "turned form";
    if (l.kind == "slab") return l.form == "round" ? "disc" : "slab";
    if (l.kind == "legs") return l.form == "trestle" ? "trestle" : "stand of legs";
    if (l.kind == "frame") return l.form == "arch" ? "arch" : "frame";
    if (l.kind == "lying") return "drum that lies";
    if (l.kind == "wheel") return l.number("flat") > 0 ? "wheel that lies" : (l.form.empty() ? "wheel" : l.form == "vanes" ? "wheel of vanes" : "solid wheel");
    if (l.kind == "crystal") return l.form == "cluster" ? "cluster of crystals" : l.form == "shard" ? "shard" : "crystal";
    if (l.kind == "coil") return l.form == "spiral" ? "spiral" : "coil";
    if (l.kind == "net") return l.form == "web" ? "web" : "net";
    if (l.kind == "plate") return l.form == "mask" ? "mask" : l.form == "shield" ? "shield" : "plate";
    if (l.kind == "pile") return "pile of " + (l.form.empty() ? std::string("balls") : l.form);
    if (l.kind == "shell") return l.form == "fan" ? "fan shell" : l.form == "cone" ? "cone shell" : "spiral shell";
    if (l.kind == "horn") return l.form == "spiral" ? "ram's horn" : "horn";
    return l.kind;
}

// The heights and widths of the roles at the middle of the craft's sizes, in metres.
const double kHigh[kThingRoles] = {0.75, 2.1, 1.5, 2.4, 1.3, 1.5, 1.3, 1.1}, kWide[kThingRoles] = {0.7, 0.5, 0.55, 0.8, 0.85, 0.85, 0.7, 0.85};

// The builds of each role, by name, if the craft says none.
Weights builds_of(const CraftRecord& c, int role) {
    switch (role) {
        case 0: return or_else(c.containers, {{"jar", 3}, {"stand", 1}, {"pile", 1}, {"hung", 1}, {"tub", 1}});
        case 1: return or_else(c.lights, {{"fire", 1}, {"cage", 1}});
        case 2: return or_else(c.markers, {{"board", 1}, {"glyph", 1}});
        case 3: return or_else(c.monuments, {{"forms", 2}, {"spire", 1}, {"ring", 1}});
        case 4: return or_else(c.machinery, {{"grammar", 2}, {"engine", 1}, {"mill", 1}});
        case 5: return or_else(c.vessels, {{"boiler", 1}, {"tank", 1}});
        case 6: return or_else(c.instruments, {{"console", 1}, {"rack", 1}, {"antenna", 1}, {"coil", 1}});
        default: return or_else(c.carts, {{"cart", 2}, {"stall", 1}});
    }
}

// The hand-made kind a `made` build of a role stands for, the k-th of it (from 0).
const char* made_kind(int role, int k) {
    static const char* const kContainers[3] = {"crate", "barrel", "goods"};
    static const char* const kMachinery[2] = {"machine", "engine"};
    static const char* const kVessels[2] = {"boiler", "tank"};
    static const char* const kInstruments[4] = {"console", "rack", "antenna", "coil"};
    switch (role) {
        case 0: return kContainers[k % 3];
        case 1: return "lamp";
        case 2: return "sign";
        case 4: return kMachinery[k % 2];
        case 5: return kVessels[k % 2];
        case 6: return kInstruments[k % 4];
        default: return "crate";
    }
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
        // its ground: one tile, or (as large and as broad as the craft builds) up to three across and three back
        const double broad = c.size * (1.15 - c.slender);
        const double g1 = rng.uniform(), g2 = rng.uniform(), g3 = rng.uniform(), g4 = rng.uniform();
        const double big = role == 3 || role == 7 || role == 5 ? 1.35 : role == 4 ? 1.15 : 1.0;
        r.w = 1 + (g1 < broad * 0.75 * big ? 1 : 0) + (g2 < broad * broad * 0.6 * big ? 1 : 0);
        r.h = 1 + (g3 < broad * broad * 0.45 * big ? 1 : 0) + (g4 < broad * broad * broad * 0.4 * big ? 1 : 0);
        if (role >= 4 && role <= 6 && r.w == 1 && rng.chance(0.4)) r.w = 2;  // (the things of the yards stand as the kinds they stand in for)
        // how large: its height and its width by its role, by how slender the craft builds and how large
        const double vary = rng.range(0.75, 1.3);
        const double vary_w = rng.range(0.8, 1.2);
        const double grow = 0.55 + 1.0 * c.size;
        high = std::clamp(kHigh[role] * (0.55 + 1.0 * c.slender) * grow * vary, 0.2, 4.7);
        wmax = 0.98 * r.w;
        wide = std::clamp(kWide[role] * (1.25 - 0.95 * c.slender * std::sqrt(c.slender)) * grow * vary_w * (r.w + 1) / 2.0, 0.08, wmax);
        deep_max = 1.96 * r.h;
        // the orders of this role: the k-th thing takes the k-th build, kind of part, foot and cap of each
        FeatureRng order = roll_.fork(7);
        for (int p = 0; p < kPurposes; ++p) kinds_[p] = order_of(order, serving(static_cast<Purpose>(p)));
        feet_ = order_of(order, or_else(c.feet, {{"none", 1}}));
        caps_ = order_of(order, or_else(c.caps, {{"none", 1}}));
        builds_ = order_of(order, builds_of(c, role));
        // the parts of its stack
        const int span = c.stack_hi - c.stack_lo, count = std::max(1, catalogue_count(c, role));
        n = c.stack_lo + (span > 0 ? (k * span / std::max(1, count - 1) + rng.below(2)) % (span + 1) : 0);
        if (role == 3) n = std::min(9, n + rng.below(3));
        n = std::clamp(n, 1, 9);
        arm = pick(rng, or_else(c.arms, {{"none", 1}}));
        main_of = material();
        one_material = rng.chance(0.6);
        glow_ = pick(rng, or_else(c.glows, {{"lamp", 1}}));
        cell_ = 0.04 + 0.02 * rng.below(4);
        start_ = 1 + rng.below(63);
    }

    ObjectRecord thing() {
        const std::string build = nth(builds_);
        if (build == "made") {
            made(made_kind(role_, k_));
        } else {
            switch (role_) {
                case 0: container(build); break;
                case 1: light(build); break;
                case 2: marker(build); break;
                case 3: monument(build); break;
                case 4: machinery(build); break;
                case 5: vessel(build); break;
                case 6: instrument(build); break;
                default: cart(build); break;
            }
        }
        if (made_) return r;
        if (role_ == 2 || role_ == 3) open_top(c.hollow * 0.6);
        anything();
        dress();
        dress_more();
        glow_others();
        extras();
        more_stacks();
        motion();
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
    double high = 1, wide = 0.5, wmax = 0.98, deep_max = 1.96;
    int n = 2, members = 1;
    std::string layout, arm, main_of, glow_, said;
    bool one_material = true, has_arm = false, stiff = false, made_ = false;  // stiff: nothing of it steps aside, floats or leans
    double cell_ = 0.06;
    int start_ = 1;

    // ---- choosing
    std::string material() { return pick(rng, materials_); }
    // one of the craft's (or, if it names none, of all), and now and then one of all that it does not name: the whole
    // space stays within reach of every craft (`none` is a choice of the craft's alone)
    std::string pick_any(const Weights& craft_has, const std::vector<const char*>& all) {
        const bool other = rng.chance(0.06);
        const int which = rng.below(static_cast<int>(all.size()));
        const std::string mine = craft_has.empty() ? std::string(all[static_cast<std::size_t>(which)]) : pick(rng, craft_has);
        return other ? std::string(all[static_cast<std::size_t>(which)]) : mine;
    }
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
        for (std::size_t i = 0; i < names.size() && i < kKinds; ++i) {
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
        parts.push_back(Part{l, {}, {}, {}, body, false});
        return parts.size() - 1;
    }
    // a new stack at (x, y) metres from the middle of the ground: the next part pushed starts it
    void stack_at(double x, double y) {
        ThingLine s = make("stack", "");
        s.set("at", round2(std::clamp(x, -1.5, 1.5))), s.set("back", round2(std::clamp(y, -3.0, 3.0)));
        pending_.push_back(s);
    }
    std::size_t push_stack(const ThingLine& l, bool body = true) {
        const std::size_t at = push(l, body);
        parts[at].pre = pending_;
        parts[at].fresh = !pending_.empty();
        pending_.clear();
        return at;
    }
    std::vector<ThingLine> pending_;

    // a part of that kind, `w` across at its widest and `t` high
    ThingLine body(const std::string& kd, double w, double t, const std::string& of) {
        ThingLine l = make("part", kd, "", of);
        const auto form = [&](std::initializer_list<const char*> forms) {
            const int count = static_cast<int>(forms.size()), which = rng.below(count);
            l = make("part", kd, *(forms.begin() + which), of);
        };
        w = round2(std::clamp(w, 0.04, 2.95)), t = round2(std::clamp(t, 0.04, 4.7));
        const double deep_room = std::min(deep_max, 2.0 * w);
        if (kd == "block") {
            const double deep = rng.range(0.5, 1.2);
            l.set("wide", w), l.set("tall", t);
            if (rng.chance(0.4)) l.set("deep", round2(std::clamp(w * deep, 0.04, deep_room)));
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
            const double across = std::clamp(std::max(w, std::min(t, 1.0)), 0.16, 2.9);
            l.set("wide", round2(across)), l.set("thick", round2(std::max(0.03, across * thick))), l.set("deep", round2(deep));
        } else if (kd == "board") {
            const double tall = rng.range(0.4, 1.0);
            l.set("wide", std::max(0.2, w)), l.set("tall", round2(std::clamp(std::min(t, w * tall * 1.2), 0.12, 2.0)));
        } else if (kd == "banner") {
            form({"straight", "points", "waves"});
            l.set("wide", std::max(0.14, w)), l.set("tall", std::clamp(t, 0.2, 3.0));
        } else if (kd == "wheel") {
            form({"spoked", "spoked", "solid", "vanes"});
            const double spokes = rng.below(9) + 3, flat = rng.chance(0.25) ? 1 : 0, deep = rng.range(0.06, 0.2), hub = rng.chance(0.4) ? rng.range(0.06, 0.2) : 0.0, rim = rng.range(0.04, 0.12);
            const double across = std::clamp(flat > 0 ? w : std::min(w, std::max(0.2, t)), 0.12, 2.9);
            l.set("wide", round2(across)), l.set("spokes", spokes), l.set("flat", flat), l.set("deep", round2(deep)), l.set("hub", round2(hub)), l.set("thick", round2(rim));
        } else if (kd == "basin") {
            form({"round", "round", "square"});
            const double rim = rng.range(0.04, 0.12);
            l.set("wide", std::max(0.14, w)), l.set("tall", round2(std::clamp(std::min(t, w * 0.6), 0.06, 1.2))), l.set("rim", round2(rim));
        } else if (kd == "lying") {
            form({"drum", "drum", "barrel", "capsule"});
            l.set("wide", std::max(0.14, w)), l.set("tall", round2(std::clamp(std::min(t, w * 0.9), 0.08, 2.4)));
        } else if (kd == "horn" || kd == "tusk") {
            if (kd == "horn") form({"curve", "curve", "spiral"});
            const double thick = rng.range(0.2, 0.5), bend = rng.range(0.1, 0.9), way = rng.chance(0.5) ? 1 : -1;
            l.set("wide", round2(std::clamp(w * thick, 0.04, kd == "horn" ? 1.4 : 0.9))), l.set("tall", std::max(0.15, t)), l.set("bend", round2(kd == "tusk" ? bend * 0.6 : bend)), l.set("way", way);
        } else if (kd == "bone") {
            form({"standing", "lying"});
            const double thick = rng.range(0.15, 0.35);
            // (a bone that lies is as long as its ground is wide, at most)
            l.set("wide", round2(std::clamp(w * thick, 0.05, 0.6))), l.set("tall", round2(std::clamp(l.form == "lying" ? std::min(t, wmax) : t, 0.15, 3.5)));
        } else if (kd == "shell") {
            form({"spiral", "fan", "cone"});
            const double turns = rng.range(1.5, 4.5), ribs = rng.below(12) + 5;
            l.set("wide", std::max(0.14, w)), l.set("tall", round2(std::clamp(std::min(t, w * 1.3), 0.12, 2.5))), l.set("turns", round2(turns)), l.set("ribs", ribs);
        } else if (kd == "crystal") {
            form({"prism", "cluster", "shard"});
            const double thin = rng.range(0.3, 0.7), facets = rng.below(6) + 3, lean = rng.range(-0.3, 0.3), count = rng.below(6) + 2;
            l.set("wide", round2(std::clamp(w * thin, 0.05, 1.6))), l.set("tall", std::max(0.15, t)), l.set("facets", facets), l.set("lean", round2(lean)), l.set("count", count);
        } else if (kd == "coil") {
            form({"helix", "helix", "spiral"});
            const double turns = rng.below(12) + 2, thick = rng.range(0.02, 0.07);
            l.set("wide", std::max(0.1, w)), l.set("tall", std::max(0.1, t)), l.set("turns", turns), l.set("thick", round2(thick));
        } else if (kd == "net") {
            form({"grid", "web"});
            const double cell = rng.range(0.06, 0.2);
            l.set("wide", std::max(0.2, w)), l.set("tall", std::max(0.2, t)), l.set("cell", round2(cell));
        } else if (kd == "sail") {
            form({"square", "triangle"});
            const double belly = rng.range(0.0, 0.4);
            l.set("wide", std::max(0.2, w)), l.set("tall", round2(std::clamp(t, 0.2, 3.5))), l.set("belly", round2(belly));
        } else if (kd == "awning") {
            form({"flat", "peaked"});
            const double slope = rng.range(0.1, 0.8), deep = rng.range(0.7, 1.4);
            l.set("wide", std::max(0.3, w)), l.set("tall", round2(std::clamp(t, 0.3, 3.0))), l.set("slope", round2(slope)), l.set("deep", round2(std::clamp(w * deep, 0.3, deep_max)));
        } else if (kd == "plate") {
            form({"round", "oval", "shield", "mask", "square"});
            const double tall = rng.range(0.7, 1.4);
            l.set("wide", std::max(0.1, w)), l.set("tall", round2(std::clamp(std::min(t, w * tall), 0.08, 2.5)));
        } else if (kd == "pile") {
            form({"balls", "bricks", "sacks", "logs", "stones", "crates"});
            const double size = rng.range(0.08, 0.3), lay = rng.below(2);
            l.set("wide", std::max(0.2, w)), l.set("tall", round2(std::clamp(std::min(t, w * 0.8), 0.1, 2.0))), l.set("size", round2(size)), l.set("lay", lay);
        } else if (kd == "flame") {
            l = make("part", kd, "", glow_);
            l.set("wide", round2(std::clamp(w * 0.5, 0.04, 1.2))), l.set("tall", round2(std::clamp(t, 0.08, 1.5)));
        } else if (kd == "spark") {
            l = make("part", kd, "", glow_);
            const double points = rng.chance(0.5) ? 4 : 8;
            l.set("wide", round2(std::clamp(std::min(w, t), 0.06, 0.8))), l.set("points", points);
        } else if (kd == "orb") {
            l.set("wide", round2(std::clamp(std::min(w, std::max(0.06, t)), 0.06, 2.4)));
        } else if (kd == "dish") {
            const double tilt = rng.range(0.0, 1.0), deep = rng.range(0.05, 0.2);
            l.set("wide", std::max(0.16, w)), l.set("tilt", round2(tilt)), l.set("deep", round2(deep));
        } else if (kd == "desk") {
            const double back = rng.range(1.2, 2.0), deep = rng.range(0.5, 1.0);
            l.set("wide", std::max(0.2, w)), l.set("tall", round2(std::clamp(t * 0.55, 0.1, 1.6))), l.set("back", round2(std::clamp(t * 0.55 * back, 0.12, 2.8))),
                l.set("deep", round2(std::clamp(w * deep, 0.1, deep_max)));
        }
        return l;
    }

    // a pole `t` high: a post, or a thin part of another kind
    // what a part is made of, if it is of a material (a flame and a spark are of a light): else the thing's own
    std::string solid_of(const ThingLine& l) const { return l.kind == "flame" || l.kind == "spark" || l.of.empty() ? main_of : l.of; }
    // what a cart carries: any of the craft's kinds of part, but those that stand on feet or are spread out
    std::string cargo() {
        return kind(kAny);
    }
    ThingLine pole(double t) {
        const std::string kd = nth(kinds_[kPole]);
        const double thin = rng.range(0.25, 0.45);
        return body(kd, kd == "post" ? std::max(wide, 0.3) : std::max(0.08, wide * thin), t, main_of);
    }

    bool wants_open(const ThingLine& l) const { return hollow_able(l); }

    // what a thing stands on: `fw` wide and `fh` high; legs carry a part `top` wide
    void foot(const std::string& name, double fw, double fh, double top) {
        if (name == "none") return;
        const std::string of = rng.chance(0.5) ? main_of : material();
        fw = round2(std::clamp(fw, 0.06, wmax)), fh = round2(std::max(0.03, fh));
        if (name == "plinth") {
            const bool low = fh <= 0.3 && rng.chance(0.5);
            ThingLine l = make("part", low ? "slab" : "block", "", of);
            l.set("wide", fw), l.set("tall", fh);
            push_stack(l, false);
        } else if (name == "steps") {
            const int steps = 2 + rng.below(2);
            for (int i = 0; i < steps; ++i) {
                ThingLine l = make("part", "slab", "", of);
                l.set("wide", round2(std::min(wmax, fw * (1.0 + 0.2 * (steps - 1 - i))))), l.set("tall", round2(std::max(0.03, fh / steps)));
                push_stack(l, false);
            }
        } else if (name == "drum") {
            ThingLine l = make("part", "drum", "", of);
            l.set("wide", fw), l.set("tall", fh);
            push_stack(l, false);
        } else if (name == "wheels") {
            // a low frame on wheels: a slab carried by a wheel that lies (a turntable) or by solid wheels at its sides
            ThingLine w = make("part", "wheel", "solid", of);
            const double spokes = rng.below(5) + 4;
            w.set("wide", fw), w.set("flat", 1), w.set("deep", round2(std::clamp(fh, 0.04, 1.0))), w.set("spokes", spokes);
            push_stack(w, false);
        } else {
            const double count = rng.below(2) + 3, thick = rng.range(0.035, 0.07);
            ThingLine l = make("part", "legs", name == "trestle" ? "trestle" : "splay", of);
            l.set("count", count), l.set("wide", fw), l.set("top", round2(std::clamp(top, 0.06, fw))), l.set("tall", fh), l.set("thick", round2(thick));
            push_stack(l, false);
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
        if (name == "crystal" || name == "orb" || name == "flame") {
            ThingLine l = body(name, std::max(0.08, cw * 0.8), std::max(0.1, ch * 2), of);
            push(l, false);
            if (name != "flame") parts.back().dress.push_back(glow_line("whole"));
            return;
        }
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
        const std::string lay = pick_any(c.layouts, layout_kinds());
        const int count = std::min(12, std::max(drawn, least));
        if (count < 2 || (least < 2 && (!grouped || c.groups_hi < 2))) return;
        members = count;
        layout = how ? how : lay;
        const double across = 0.94 * r.w;
        wmax = layout == "row" ? across / members : layout == "grid" ? across / std::max(1.0, std::ceil(std::sqrt(static_cast<double>(members)))) : 0.34 * r.w;
        wide = layout == "row" || layout == "grid" ? std::min(wide, wmax) : std::min(wide * 0.6, wmax);
    }

    // an arm from a part, and what hangs from it
    void arm_on(std::size_t at, const std::string& kd, const std::string& side, double reach, std::vector<ThingLine> hung) {
        Part& p = parts[at];
        const std::string of = rng.chance(0.6) ? solid_of(p.line) : material();
        ThingLine a = make("arm", kd, side, of);
        const double drop = between(rng, 0.04, 0.2), rise = between(rng, 0.12, 0.45), where = between(rng, 0.8, 1.0), thick = between(rng, 0.03, 0.07), turns = between(rng, 0.5, 2.5),
                     bend = between(rng, -0.6, 0.8);
        a.set("long", round2(std::clamp(members > 1 ? std::min(reach, 0.25) : reach, 0.05, 2.0))), a.set("drop", drop), a.set("rise", rise), a.set("at", where), a.set("thick", thick);
        if (kd == "curl") a.set("turns", turns);
        if (kd == "bend") a.set("bend", bend);
        p.dress.push_back(a);
        // its tip, if the craft ends its arms in tips
        const std::string tip = pick_any(c.tips, tip_kinds());
        const bool tipped = rng.chance(c.tipped);
        if (tipped && tip != "none") {
            ThingLine t = make("tip", tip, "", rng.chance(0.6) ? of : material());
            const double size = between(rng, 0.06, 0.22);
            t.set("size", size);
            p.dress.push_back(t);
        }
        for (ThingLine& h : hung) {
            if (h.word == "part") h.word = "hangs";
            p.dress.push_back(h);
        }
        // more that hangs along it, if the craft hangs things along its arms
        const bool along = rng.chance(c.along) && (kd == "straight" || kd == "bracket" || kd == "bend" || kd == "curl");
        if (along) {
            const int more = 1 + rng.below(3);
            for (int i = 0; i < more; ++i) {
                const std::string kd2 = kind(kHead);
                const double hw = between(rng, 0.08, 0.2), ht = between(rng, 0.1, 0.3);
                const std::string hof = material();
                ThingLine h = body(kd2 == "frame" || kd2 == "legs" || kd2 == "awning" ? "orb" : kd2, hw, ht, hof);
                h.word = "hangs";
                const double where2 = between(rng, 0.15, 0.95);
                h.set("along", where2);
                p.dress.push_back(h);
            }
        }
        // an arm from the arm, if the craft branches its arms
        const bool branch = rng.chance(c.branch);
        if (branch) {
            const std::string bk = pick(rng, or_else(c.arms, {{"straight", 1}}));
            ThingLine b = make("branch", bk == "none" ? "straight" : bk, side_of(rng.chance(0.3)), of);
            const double blong = between(rng, 0.1, 0.4), bat = between(rng, 0.3, 0.9), brise = between(rng, 0.08, 0.3);
            b.set("long", blong), b.set("at", bat), b.set("rise", brise), b.set("thick", round2(std::max(0.02, thick * 0.8)));
            p.dress.push_back(b);
            const bool hangs_from = rng.chance(0.5);
            if (hangs_from) {
                const std::string hk = kind(kHead);
                const double hw = between(rng, 0.08, 0.18), ht = between(rng, 0.1, 0.25);
                const std::string hof = material();
                ThingLine h = body(hk, hw, ht, hof);
                if (h.kind == "frame" || h.kind == "legs" || h.kind == "awning") h = body("orb", 0.12, 0.12, h.of);
                h.word = "hangs";
                p.dress.push_back(h);
            }
        }
        has_arm = true;
    }
    std::string side_of(bool both) {
        const int which = rng.below(20);
        if (both) return which < 14 ? "both" : "round";
        return which < 8 ? "east" : which < 16 ? "west" : which < 18 ? "south" : "north";
    }
    // how high above the ground a part's top is
    double top_of(std::size_t at) const {
        double z = 0;
        for (std::size_t i = 0; i <= at && i < parts.size(); ++i) {
            if (parts[i].fresh) z = 0;
            z += height_of(parts[i].line) + parts[i].line.number("floats");
        }
        return z;
    }
    double top_now() const { return parts.empty() ? 0.0 : top_of(parts.size() - 1); }

    ThingLine glow_line(const std::string& kd) { return make("glow", kd, "", glow_); }
    ThingLine pattern_line(const std::string& on) {
        const std::string of = accent(on);
        ThingLine l = make("pattern", "", "", of);
        l.set("rule", c.rule), l.set("cell", cell_), l.set("start", start_);
        l.free = c.free;
        // a life-like or a cyclic automaton, if the craft's patterns are of those
        const std::string how = pick(rng, or_else(c.patterns, {{"rule", 1}}));
        const double born = 8 + 2 * rng.below(60), survive = 4 + 4 * rng.below(60), states = 3 + rng.below(6), steps = 1 + rng.below(8);
        if (how == "life") l.set("born", born), l.set("survive", survive), l.set("steps", steps);
        if (how == "cyclic") l.set("states", states), l.set("steps", steps);
        const bool raised = rng.chance(c.relief), cut = rng.chance(0.5), all = rng.chance(c.faces);
        if (raised) l.set("relief", cut ? -1 : 1);
        if (all) l.set("faces", 1);
        return l;
    }
    ThingLine frieze_line(const std::string& on) {
        const std::string of = accent(on);
        ThingLine l = make("frieze", "", "", of);
        const double at = between(rng, 0.2, 0.85), tall = between(rng, 0.08, 0.24);
        l.set("at", at), l.set("tall", tall), l.set("rule", c.rule), l.set("cell", cell_), l.set("start", start_);
        l.free = c.free;
        const bool raised = rng.chance(c.relief), cut = rng.chance(0.5);
        if (raised) l.set("relief", cut ? -1 : 1);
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
        const bool all = rng.chance(c.faces), raised = rng.chance(c.relief), both = rng.chance(0.5), cut = rng.chance(0.5);
        if (all) l.set("faces", both ? 2 : 1);
        if (raised) l.set("relief", cut ? -1 : 1);
        return l;
    }
    ThingLine liquid_line() {
        const std::string what = pick(rng, or_else(c.liquids, {{"water", 1}}));
        const bool ripples = rng.chance(0.5);
        ThingLine l = make("liquid", ripples ? "ripple" : "still", "", what);
        const double level = between(rng, 0.5, 1.0);
        l.set("level", level);
        return l;
    }
    ThingLine plant_line() {
        std::string name = pick(rng, or_else(c.plants, {{"generated-1", 1}}));
        ThingLine l = make("plant", "", "", name);
        const double individual = rng.below(8);
        l.set("individual", individual);
        return l;
    }
    ThingLine moves_line(const std::string& kd) {
        ThingLine l = make("moves", kd);
        const double speed = 1 + (rng.chance(0.25) ? rng.below(3) + 1 : 0), amount = between(rng, 0.02, 0.12), way = rng.chance(0.5) ? 1 : -1;
        l.set("speed", speed), l.set("amount", amount), l.set("way", way);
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
            push_stack(l);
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
    // a vessel that hangs is open above, or closed by a lid of its own (a cap is a part of its own under an arm)
    void open_or_lid(ThingLine& v) {
        const double mouth = between(rng, 0.6, 0.9);
        if (wants_open(v) && rng.chance(0.7)) v.set("hollow", mouth);
    }
    // a hollow body, filled
    void fill(std::size_t at) {
        Part& p = parts[at];
        if (!wants_open(p.line) && p.line.kind != "basin") return;
        if (wants_open(p.line) && p.line.number("hollow") <= 0) p.line.set("hollow", 0.8);
        own_dress(p, liquid_line());
    }

    // a hand-made kind, opened to the craft: its materials, its paints, its light
    void made(const char* kd) {
        r = made_thing(c, kd);
        r.name = c.name + " " + role_name(role_) + " " + std::to_string(k_ + 1);
        r.role = role_name(role_);
        const std::string of = main_of;
        for (ThingLine& l : r.lines)
            if (l.word == "made") l.of = of;
        // the choices of the kind that the craft makes for it (1 the first of its list); the rest as each object's seed
        // chooses
        for (ThingLine& l : r.lines)
            if (l.word == "made" && std::string_view(kd) != "machine")
                for (const BuildingChoice& ch : object_choices(kd)) {
                    const bool chosen = rng.chance(0.75);
                    const double value = 1 + rng.below(static_cast<int>(ch.values.size()));
                    if (chosen) l.set(ch.key, value);
                }
        r.lines.push_back(glow_line("whole"));
        if (std::string_view(kd) == "machine") {
            for (const ThingLine& l : machine_lines()) r.lines.push_back(l);
        }
        r.note = "the hand-made " + std::string(kd) + ", made in " + of + ", painted " + r.paint + " and " + r.trim + ", its light " + glow_;
        made_ = true;
    }
    // the grammar of a made machine: the craft's
    std::vector<ThingLine> machine_lines() const {
        std::vector<ThingLine> out;
        ThingLine v = make("machine", "volumes");
        v.set("box", weight_of(c.volumes, "box")), v.set("upright", weight_of(c.volumes, "upright")), v.set("lying", weight_of(c.volumes, "lying"));
        if (c.volumes.empty()) v.set("box", 1), v.set("upright", 1), v.set("lying", 1);
        out.push_back(v);
        ThingLine t = make("machine", "tops");
        static const char* const kTops[8] = {"none", "dome", "cone", "hopper", "housing", "stack", "dish", "wheel"};
        for (const char* name : kTops) t.set(name, std::min(10.0, weight_of(c.tops, name)));
        if (c.tops.empty()) t.set("none", 2), t.set("dome", 1), t.set("cone", 1), t.set("hopper", 1), t.set("housing", 1), t.set("stack", 1);
        out.push_back(t);
        ThingLine s = make("machine", "shape");
        s.set("mirror", c.mirror), s.set("tall", c.tall), s.set("wide", c.wide), s.set("deep", c.deep), s.set("sides", c.sides), s.set("plinth", c.plinth);
        out.push_back(s);
        ThingLine f = make("machine", "faces");
        f.set("rule", c.face_rule), f.free = c.face_free;
        out.push_back(f);
        ThingLine l = make("machine", "lights", "", glow_);
        l.set("count", c.mlights), l.set("core", std::min(1.0, c.lit + (c.mlights > 0 ? 0.3 : 0.0)));
        out.push_back(l);
        ThingLine p = make("machine", "pipes");
        p.set("count", c.pipes);
        out.push_back(p);
        ThingLine u = make("machine", "turns");
        u.set("wheel", c.turns), u.set("fan", c.turns * 0.7);
        out.push_back(u);
        // (its volumes by its weights)
        for (ThingLine& o : out)
            for (auto& kv : o.numbers) kv.second = round2(kv.second);
        return out;
    }

    // ---- containers
    void container(const std::string& build) {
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
                const double across = rng.range(1.1, 1.4), fillw = rng.range(0.55, 0.85), part = rng.range(0.3, 0.5);
                const ThingLine fr = body("frame", std::clamp(wide * across, 0.3, wmax), tall, main_of);
                const double room = std::max(0.1, fr.number("wide") - 2 * fr.number("thick"));
                ThingLine v = body(kd, std::clamp(room * fillw, 0.1, 0.9), tall * part, of);
                open_or_lid(v);
                v.word = "hangs";
                const std::size_t at = push_stack(fr);
                parts[at].dress.push_back(v);
                has_arm = true;
            } else {
                const double base = rng.range(0.5, 0.8), low = rng.range(0.04, 0.08), fillw = rng.range(0.6, 0.9), part = rng.range(0.5, 0.8), reach = rng.range(0.2, 0.4);
                if (f == "plinth" || f == "steps" || f == "drum") foot(f, wide * base, tall * low, 0);
                const ThingLine p = pole(tall * (cp == "none" ? 1.0 : 0.92));
                const std::size_t at = push_stack(p);
                cap(cp, tall * 0.08);
                ThingLine v = body(kd, std::clamp(wide * fillw, 0.14, 0.8), std::min(high * part, tall * 0.5), of);
                open_or_lid(v);
                const std::string side = side_of(false);
                arm_on(at, arm, side, std::max(reach, v.number("wide") / 2 + 0.06), {v});
                // (what hangs, hangs from a hook at times, if the craft's arms end in nothing else)
                const bool hooked = rng.chance(0.3);
                std::vector<ThingLine>& d = parts[at].dress;
                std::size_t a = 0;
                while (a < d.size() && d[a].word != "arm") ++a;
                if (hooked && a < d.size() && (a + 1 >= d.size() || d[a + 1].word != "tip")) {
                    ThingLine t = make("tip", "hook", "", d[a].of);
                    t.set("size", 0.08);
                    d.insert(d.begin() + static_cast<std::ptrdiff_t>(a) + 1, t);
                }
            }
            return;
        }
        if (build == "tub" || build == "basin" || build == "cauldron") {
            // a wide, low vessel, open above: a tub, a basin of a liquid, a cauldron on legs that steams
            group(build == "tub" ? 0.25 : 0.1);
            const double across = rng.range(1.15, 1.4), part = rng.range(0.5, 0.75), low = rng.range(0.08, 0.2), under = rng.range(0.7, 1.0);
            const double w = std::clamp(wide * across, 0.16, wmax), t = std::max(0.12, high * part);
            if (build == "cauldron") f = rng.chance(0.7) ? "legs" : f;
            const bool use_foot = f != "none" && (n >= 2 || build == "cauldron");
            if (use_foot) foot(f, w * under, high * (build == "cauldron" ? low * 2.5 : low), w * 0.6);
            ThingLine b = build == "basin" ? body("basin", w, t * 0.6, main_of) : body(build == "cauldron" ? "turned" : nth(kinds_[kBowl]), w, t, main_of);
            if (build == "cauldron") b.set("belly", 0.7), b.set("neck", 0.75), b.set("lip", 0.1);
            widen_above(b, w);
            const double mouth = between(rng, 0.75, 0.92);
            if (wants_open(b)) b.set("hollow", mouth);
            const std::size_t at = push_stack(b);
            if (build != "tub") parts[at].dress.push_back(liquid_line());
            if (build == "cauldron") parts[at].dress.push_back(moves_line("steam"));
            said = build == "tub" ? "a tub" : build == "basin" ? "a basin" : "a cauldron";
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
        if (build == "crate" || build == "chest") {
            // a box of the craft's stuff, battened or strapped; a chest under a vault, with rings to carry it by
            group(build == "crate" ? 0.3 : 0.1);
            const int stack = build == "crate" ? 1 + rng.below(std::clamp(n, 1, 3)) : 1;
            const double side = std::clamp(std::min(wide, high * 0.9), 0.2, wmax), lid = rng.range(0.15, 0.3);
            for (int i = 0; i < stack; ++i) {
                ThingLine b = make("part", "block", "", main_of);
                b.set("wide", round2(side)), b.set("tall", round2(side * (build == "chest" ? 0.55 : 1.0)));
                if (build == "chest") b.set("deep", round2(std::min(deep_max, side * 0.6)));
                const std::size_t at = push_stack(b);
                const bool straps = rng.chance(0.5);
                ThingLine p = make("panel", straps ? "straps" : "battens");
                const double cell = rng.range(0.25, 0.6);
                p.set("cell", round2(cell));
                parts[at].dress.push_back(p);
            }
            if (build == "chest") {
                ThingLine v = make("part", "cap", "vault", main_of);
                v.set("wide", round2(side)), v.set("deep", round2(std::min(deep_max, side * 0.6))), v.set("tall", round2(side * lid));
                push(v);
                ThingLine ring = make("lugs", "ring", "both", material());
                ring.set("at", 0.7), ring.set("size", round2(std::max(0.06, side * 0.15)));
                parts[parts.size() - 2].dress.push_back(ring);
            }
            said = build == "crate" ? (stack > 1 ? std::to_string(stack) + " crates on one another" : "a crate") : "a chest";
            return;
        }
        if (build == "barrel") {
            // staves with hoops; or a barrel that lies on a trestle
            group(0.3);
            const bool lies = rng.chance(0.35);
            const std::string of = rng.chance(0.6) ? "staves" : main_of;
            if (lies) {
                ThingLine t = make("part", "legs", "trestle", main_of);
                const double tw = std::clamp(wide, 0.2, wmax);
                t.set("wide", round2(tw)), t.set("tall", round2(std::max(0.08, high * 0.2))), t.set("thick", 0.05), t.set("top", round2(tw));
                push_stack(t, false);
                ThingLine b = make("part", "lying", "barrel", of);
                b.set("wide", round2(tw)), b.set("tall", round2(std::clamp(std::min(tw * 0.7, high * 0.6), 0.1, 2.0)));
                const std::size_t at = push(b);
                parts[at].dress.push_back(band_line(0.15)), parts[at].dress.push_back(band_line(0.85));
            } else {
                ThingLine b = make("part", "turned", "", of);
                const double bw = std::clamp(wide * 0.85, 0.16, wmax);
                b.set("wide", round2(bw)), b.set("tall", round2(std::max(0.2, std::min(high, bw * 1.8)))), b.set("foot", 0.85), b.set("belly", 0.5), b.set("neck", 0.85), b.set("shoulder", 0.2);
                const std::size_t at = push_stack(b);
                parts[at].dress.push_back(band_line(0.15)), parts[at].dress.push_back(band_line(0.82));
            }
            said = lies ? "a barrel that lies" : "a barrel";
            return;
        }
        if (build == "goods") {
            // a heap of small things, or crates, barrels and sacks that stand together: stacks of their own
            const bool heap = rng.chance(0.5);
            if (heap) {
                ThingLine p = body("pile", std::clamp(wide * 1.3, 0.3, wmax), high * 0.7, main_of);
                push_stack(p);
                said = "goods heaped";
            } else {
                const int count = 2 + rng.below(3);
                const double spread = std::min(0.4 * r.w, 0.3 * count);
                for (int i = 0; i < count; ++i) {
                    const double x = (i - (count - 1) / 2.0) * spread / std::max(1, count - 1) * 2, y = (i % 2) * 0.25 - 0.1;
                    stack_at(round2(x), round2(y));
                    const std::string kd = i % 3 == 0 ? "block" : i % 3 == 1 ? "turned" : "pile";
                    const std::string bof = i == 0 ? main_of : material();
                    const double bh = high * rng.range(0.5, 1.0);
                    ThingLine b = body(kd, std::clamp(wide * 0.55, 0.12, 0.5), bh, bof);
                    push_stack(b);
                }
                said = std::to_string(count) + " goods that stand together";
            }
            return;
        }
        if (build == "amphora") {
            // slender jars with handles, on a ring of legs or leaning in a row
            group(0.4, 0, "row");
            const bool stand = rng.chance(0.4);
            if (stand) foot("legs", wide * 0.6, high * 0.25, wide * 0.4);
            ThingLine b = make("part", "turned", "", main_of);
            b.set("wide", round2(std::clamp(wide * 0.8, 0.1, wmax))), b.set("tall", round2(std::max(0.3, high * 1.2))), b.set("foot", 0.2), b.set("belly", 0.45), b.set("neck", 0.25),
                b.set("lip", 0.5), b.set("shoulder", 0.3), b.set("hollow", 0.6);
            const std::size_t at = push_stack(b);
            ThingLine h = make("lugs", "handle", "both", main_of);
            h.set("at", 0.78), h.set("size", round2(std::max(0.06, wide * 0.2)));
            parts[at].dress.push_back(h);
            said = members > 1 ? "amphorae" : "an amphora";
            return;
        }
        if (build == "rack" || build == "shelf") {
            // two posts and what joins them: a rack with jars that hang along its beam, a shelf of boards
            const double span = std::clamp(0.7 * r.w, 0.4, 1.4), t = std::max(0.6, high * 1.3);
            for (int i = 0; i < 2; ++i) {
                stack_at(i == 0 ? -span / 2 : span / 2, 0);
                ThingLine p = body("post", 0.3, t, main_of);
                push_stack(p);
            }
            ThingLine j = make("join", build == "rack" ? "beam" : "board", "", main_of);
            const double thick = between(rng, 0.04, 0.1), at = between(rng, 0.75, 1.0);
            j.set("thick", thick), j.set("at", at);
            if (build == "shelf") j.set("tall", 0.06);
            parts.back().post.push_back(j);
            const int count = 2 + rng.below(3);
            for (int i = 0; i < count; ++i) {
                ThingLine h = body(nth(kinds_[kHolder]), std::clamp(span / (count + 1), 0.08, 0.4), std::min(0.5, t * 0.3), material());
                h.word = "hangs";
                h.set("along", round2((i + 1.0) / (count + 1)));
                parts.back().post.push_back(h);
            }
            has_arm = true, stiff = true;
            said = build == "rack" ? "a rack of vessels between two posts" : "a shelf between two posts";
            return;
        }
        if (build == "pot") {
            // a pot with a plant in it
            group(0.2);
            if (f != "none" && n >= 2) foot(f, wide * 0.9, high * 0.12, wide * 0.6);
            ThingLine b = body(nth(kinds_[kBowl]), std::clamp(wide * 0.9, 0.14, wmax), std::max(0.12, high * 0.6), main_of);
            if (wants_open(b)) b.set("hollow", 0.8);
            const std::size_t at = push_stack(b);
            parts[at].dress.push_back(plant_line());
            said = "a pot with a plant in it";
            return;
        }
        if (build == "nest") {
            // a vessel that holds what it holds: a pile, an orb, a crystal, seen over its rim
            const std::string held = rng.chance(0.4) ? "pile" : rng.chance(0.5) ? "orb" : "crystal";
            ThingLine b = body("basin", std::clamp(wide * 1.2, 0.2, wmax), high * 0.4, main_of);
            const std::size_t at = push_stack(b);
            ThingLine h = body(held, b.number("wide") * 0.6, high * 0.5, material());
            h.word = "holds";
            parts[at].dress.push_back(h);
            said = "a nest that holds " + article(part_word(h));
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
    ThingLine band_line(double at) {
        ThingLine l = make("band", "", "", rng.chance(0.7) ? "iron" : accent(main_of));
        const double tall = between(rng, 0.03, 0.07);
        l.set("at", at), l.set("tall", tall);
        return l;
    }

    // ---- lights
    void light(const std::string& build) {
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
            const std::size_t at = push_stack(b);
            parts[at].dress.push_back(glow_line("fire"));
            said = members > 1 ? "fires in bowls" : "a fire in a bowl";
            return;
        }
        if (build == "cage" || build == "lamp" || build == "chandelier" || build == "beacon") {
            const double across = rng.range(0.5, 0.8), slim = rng.range(1.0, 1.6);
            if ((arm != "none" && build != "beacon") || build == "chandelier") {
                // lanterns that hang from the arms of a pole (from both, if it has two lights or more); a chandelier: a
                // ring of lights that hangs from a crook
                const double base = rng.range(0.5, 0.9), low = rng.range(0.03, 0.07), reach = rng.range(0.25, 0.5);
                if (f == "plinth" || f == "steps" || f == "drum") foot(f, std::max(0.16, wide * base), high * low, 0);
                const ThingLine p = pole(high * (cp == "none" ? 1.0 : 0.92));
                const std::size_t at = push_stack(p);
                cap(cp, high * 0.08);
                const double cw = std::clamp(wide * across, 0.18, 0.5), ct = std::clamp(cw * slim, 0.2, 0.8);
                std::vector<ThingLine> hung;
                if (build == "chandelier") {
                    ThingLine ring = make("part", "wheel", "spoked", material());
                    const double spokes = 3 + rng.below(5);
                    ring.set("wide", round2(std::clamp(cw * 1.6, 0.2, 0.9))), ring.set("flat", 1), ring.set("deep", 0.04), ring.set("spokes", spokes), ring.set("thick", 0.04);
                    hung.push_back(ring);
                    hung.push_back(glow_line("band"));
                    ThingLine orb = body("orb", std::clamp(cw * 0.6, 0.08, 0.3), 0.2, "glass");
                    hung.push_back(orb);
                    hung.push_back(glow_line("whole"));
                } else {
                    if (rng.chance(0.5)) {
                        ThingLine hood = make("hangs", "cap", "cone", material());
                        hood.set("wide", round2(cw * 1.25)), hood.set("tall", round2(std::max(0.05, cw * 0.4)));
                        hung.push_back(hood);
                    }
                    const int each = std::clamp(lamps, 1, 3);
                    for (int i = 0; i < each; ++i) {
                        ThingLine cage = body("cage", cw, ct, material());
                        cage.word = "hangs";
                        hung.push_back(cage);
                        hung.push_back(glow_line("pane"));
                    }
                }
                const bool both = lamps >= 2 && rng.chance(0.75);
                const std::string side = side_of(both);
                arm_on(at, build == "chandelier" ? (arm == "none" || arm == "straight" ? "crook" : arm) : arm, side, std::max(reach, cw / 2 + 0.08), hung);
                said = build == "chandelier" ? "a chandelier that hangs" : both ? "lanterns that hang" : "a lantern that hangs";
                stiff = true;
                return;
            }
            if (build == "cage" && rng.chance(0.5)) {
                // lanterns that hang in a frame, one under another from its beam
                const double fw = rng.range(1.1, 1.5), fillw = rng.range(0.5, 0.8);
                const int count = std::clamp(lamps, 1, 3);
                const ThingLine fr = body("frame", std::clamp(std::max(wide, 0.4) * fw, 0.4, wmax), high, main_of);
                const double room = std::max(0.12, fr.number("wide") - 2 * fr.number("thick") - 0.06);
                const double cw = std::clamp(room * fillw, 0.12, 0.5), ct = std::clamp(cw * slim, 0.14, std::max(0.14, high * 0.6 / count));
                const std::size_t at = push_stack(fr);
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
            // a lantern stands on a pole or a pillar, under a cap; so many lanterns on one another, if it has so many lights; a
            // beacon's light pulses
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
                if (build == "beacon") parts[at].dress.push_back(moves_line("pulse"));
            }
            cap(cp == "none" ? "cone" : cp, high * cap_part);
            said = build == "beacon" ? "a beacon" : count > 1 ? "lanterns on a post" : "a lantern on a post";
            return;
        }
        if (build == "glass" || build == "orb" || build == "crystal") {
            // a form of glass that glows whole: on a foot, on a pole; an orb; a crystal; so many of them, if it has so many lights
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
                std::string kd = build == "orb" ? "orb" : build == "crystal" ? "crystal" : (i == 0 ? nth(kinds_[kHead]) : kind(kHead));
                if (kd == "frame" || kd == "board" || kd == "banner" || kd == "awning" || kd == "net" || kd == "legs" || kd == "sail" || kd == "flame" || kd == "spark") kd = "turned";
                ThingLine g = body(kd, w, room / count, build == "crystal" && rng.chance(0.5) ? material() : "glass");
                const std::size_t at = push_stack(g, false);
                parts[at].dress.push_back(glow_line("whole"));
                w = std::max(0.12, w * rng.range(0.6, 1.0));
            }
            if (cp != "none" && rng.chance(0.5)) cap(cp, high * 0.1);
            said = build == "orb" ? "an orb that glows" : build == "crystal" ? "a crystal that glows" : count > 1 || members > 1 ? "forms of glass that glow" : "a form of glass that glows";
            return;
        }
        if (build == "candles" || build == "torch") {
            // candles on a stand that forks; a torch, a flame on a pole
            const bool torch = build == "torch";
            if (!torch && f != "none") foot(f, wide * 0.8, high * 0.08, wide * 0.5);
            const ThingLine p = pole(high * (torch ? 0.8 : 0.5));
            push_stack(p);
            if (!torch) {
                ThingLine bar = make("part", "slab", "round", main_of);
                bar.set("wide", round2(std::clamp(wide * 0.6, 0.08, wmax))), bar.set("tall", 0.04);
                const std::size_t at = push(bar, false);
                ThingLine fk = make("fork", rng.chance(0.7) ? "row" : "ring");
                const double count = std::clamp(lamps, 2, 5), spread = rng.range(0.12, 0.3);
                fk.set("count", count), fk.set("spread", round2(spread));
                parts[at].post.push_back(fk);
                ThingLine stick = make("part", "post", "", main_of);
                stick.set("wide", 0.05), stick.set("tall", round2(std::max(0.08, high * 0.25)));
                const std::size_t s = push(stick);
                parts[s].fresh = true;
            }
            ThingLine cup = make("part", "drum", "", main_of);
            cup.set("wide", round2(std::clamp(wide * 0.4, 0.06, 0.4))), cup.set("tall", 0.06), cup.set("hollow", 0.6);
            push(cup, false);
            ThingLine flame = body("flame", std::clamp(wide * 0.4, 0.06, 0.5), std::max(0.1, high * 0.15), glow_);
            push(flame, false);
            said = torch ? "a torch" : "candles on a stand that forks";
            return;
        }
        if (build == "string") {
            // lights on a line between two posts
            const double span = std::clamp(0.8 * r.w, 0.5, 2.6), t = std::max(1.0, high);
            for (int i = 0; i < 2; ++i) {
                stack_at(i == 0 ? -span / 2 : span / 2, 0);
                ThingLine p = body("post", 0.3, t, main_of);
                push_stack(p);
            }
            const std::string jof = material();
            const bool rope = rng.chance(0.5);
            ThingLine j = make("join", rope ? "rope" : "chain", "", jof);
            const double sag = between(rng, 0.1, 0.6);
            j.set("at", 0.95), j.set("sag", sag), j.set("thick", 0.03);
            parts.back().post.push_back(j);
            const int count = std::clamp(lamps + 1, 2, 7);
            for (int i = 0; i < count; ++i) {
                ThingLine h = body("orb", 0.1, 0.1, "glass");
                h.word = "hangs";
                h.set("along", round2((i + 1.0) / (count + 1)));
                parts.back().post.push_back(h);
                parts.back().post.push_back(glow_line("whole"));
            }
            has_arm = true, stiff = true;
            said = "lights on a line between two posts";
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
        const std::string kind_of_glow = build == "slot" || build == "band" || build == "pane" ? build : "slot";
        for (int i = 0; i < lamps; ++i) {
            // from the top body down, turn about; several on one body stand over one another
            const std::size_t at = last - static_cast<std::size_t>(i) % (last - first + 1);
            const int on = (lamps - 1 - (i % static_cast<int>(last - first + 1))) / static_cast<int>(last - first + 1) + 1, nth_on = i / static_cast<int>(last - first + 1);
            const ThingLine& b = parts[at].line;
            ThingLine g = glow_line(kind_of_glow);
            const double tall = height_of(b);
            g.set("at", round2((nth_on + 0.5) / on));
            if (kind_of_glow == "slot") g.set("tall", round2(std::max(0.06, tall / on * 0.6)));
            if (kind_of_glow == "band") g.set("tall", round2(std::clamp(tall * 0.08, 0.04, 0.12)));
            if (kind_of_glow == "pane") g.set("tall", round2(std::max(0.06, tall / on * 0.6))), g.set("wide", round2(std::max(0.06, b.number("wide") * 0.5)));
            parts[at].dress.push_back(g);
        }
        said = "a pillar with " + std::string(lamps == 1 ? article(kind_of_glow) : std::to_string(lamps) + " " + kind_of_glow + "s") + " of light";
    }

    // ---- markers
    void marker(const std::string& build) {
        const std::string f = nth(feet_), cp = nth(caps_);
        if (build == "board" || build == "banner" || build == "sign" || build == "mask" || build == "wheel") {
            const bool flag = build == "banner";
            const double bw = rng.range(0.8, 1.2), bt = rng.range(0.45, 0.9), fw = rng.range(0.6, 1.0), ft = rng.range(0.35, 0.6);
            const double w = flag ? std::clamp(wide * fw, 0.2, 0.7) : std::clamp(std::max(wide, 0.35) * bw, 0.25, std::min(2.4, wmax)), t = flag ? std::clamp(high * ft, 0.3, 2.2) : w * bt;
            const std::string of = flag ? "cloth" : material();
            const std::string what = flag ? "banner" : build == "mask" ? "plate" : build == "wheel" ? "wheel" : "board";
            ThingLine sign = body(what, what == "wheel" ? std::min(w, 1.2) : w, t, of);
            if (what == "board") sign.set("tall", round2(std::clamp(t, 0.12, 2.0)));
            if (what == "plate" && build == "mask") sign = make("part", "plate", "mask", of), sign.set("wide", round2(std::min(w, 1.0))), sign.set("tall", round2(std::clamp(t, 0.12, 1.2)));
            if (what == "wheel") sign.set("flat", 0);
            ThingLine shows = flag || what == "plate" ? pattern_line(of) : mark_line(of);
            if (what == "wheel") shows = moves_line("turn");
            const double base = rng.range(0.5, 0.9), low = rng.range(0.03, 0.07), reach = rng.range(0.2, 0.4);
            const bool framed = rng.chance(flag ? 0.6 : 0.35);
            stiff = true;
            if (build == "sign") {
                // a board on two posts
                const double span = std::clamp(0.75 * r.w, 0.4, 2.6), tt = std::max(0.6, high);
                // (its posts and what spans them, as the craft makes them; what hangs from that, a board or a plate)
                const std::string jk = rng.chance(0.5) ? std::string("beam") : pick(rng, or_else(c.joins, {{"beam", 1}, {"board", 1}, {"chain", 1}, {"rope", 1}}));
                const std::string hung = pick(rng, {{"board", 3}, {"plate", 1}, {"banner", 1}});
                for (int i = 0; i < 2; ++i) {
                    stack_at(i == 0 ? -span / 2 : span / 2, 0);
                    ThingLine p = pole(tt);
                    if (stands_on_feet(p)) p = body("post", 0.3, tt, main_of);
                    push_stack(p);
                }
                ThingLine j = make("join", jk == "none" || jk == "net" || jk == "cloth" || jk == "arch" ? "beam" : jk, "", main_of);
                j.set("at", 1), j.set("thick", 0.05);
                parts.back().post.push_back(j);
                if (hung != "board") {
                    const double hw = sign.number("wide"), ht = sign.number("tall");
                    sign = make("part", hung, "", hung == "banner" ? "cloth" : of);
                    sign.set("wide", hw), sign.set("tall", ht);
                }
                sign.word = "hangs";
                sign.set("wide", round2(std::max(0.14, span * 0.8))), sign.set("tall", round2(std::clamp(std::min(sign.number("tall"), tt * 0.4), 0.12, 1.0)));
                parts.back().post.push_back(sign);
                parts.back().post.push_back(mark_line(of));
                has_arm = true;
                said = "a sign on two posts";
                return;
            }
            if (arm != "none") {
                if (f == "plinth" || f == "steps" || f == "drum") foot(f, std::max(0.16, wide * base), high * low, 0);
                const double tall = flag ? std::min(4.7, std::max(high, t * 1.5)) : high;
                const ThingLine p = pole(tall * (cp == "none" ? 1.0 : 0.92));
                const std::size_t at = push_stack(p);
                cap(cp, tall * 0.08);
                sign.set("tall", round2(std::min(sign.number("tall"), std::max(0.12, tall * 0.6))));
                const std::string side = side_of(false);
                arm_on(at, arm, side, std::max(reach, sign.number("wide") + 0.04), {sign, shows});
                // (it hangs from under the arm, along it: half way out)
                for (ThingLine& l : parts[at].dress)
                    if (l.word == "arm" && (l.kind == "straight" || l.kind == "bracket")) l.set("along", 0.5);
                said = flag ? "a banner on a pole" : article(part_word(sign)) + " that hangs";
            } else if (framed && what != "wheel") {
                const double thick = 0.08;
                ThingLine fr = body("frame", std::clamp(sign.number("wide") + 2 * thick + 0.1, 0.3, wmax), std::max(high, sign.number("tall") * 1.4), main_of);
                fr.set("thick", thick);
                sign.set("wide", round2(std::max(0.14, fr.number("wide") - 2 * thick - 0.08)));
                sign.set("tall", round2(std::min(sign.number("tall"), fr.number("tall") * 0.6)));
                sign.word = "hangs";
                const std::size_t at = push_stack(fr);
                parts[at].dress.push_back(sign);
                parts[at].dress.push_back(shows);
                has_arm = true;
                said = flag ? "a banner in a frame" : article(part_word(sign)) + " in a frame";
            } else {
                if (f == "plinth" || f == "steps" || f == "drum") foot(f, std::max(0.16, wide * base), high * low, 0);
                const ThingLine p = pole(std::max(0.2, high - sign.number("tall")));
                push_stack(p);
                const std::size_t at = push(sign, false);
                parts[at].dress.push_back(shows);
                said = flag ? "a standard" : article(part_word(sign)) + " on a post";
            }
            return;
        }
        if (build == "flags") {
            // flags on a line between poles
            const int poles = 2 + (r.w >= 2 && rng.chance(0.4) ? 1 : 0);
            const double span = std::clamp(0.85 * r.w, 0.5, 2.8), t = std::max(1.0, high * 1.2);
            for (int i = 0; i < poles; ++i) {
                stack_at(-span / 2 + span * i / (poles - 1), 0);
                ThingLine p = body("post", 0.25, t, main_of);
                push_stack(p);
            }
            const std::string jof = material();
            const bool rope = rng.chance(0.6);
            ThingLine j = make("join", rope ? "rope" : "cloth", "", jof);
            const double sag = between(rng, 0.1, 0.5), flags = 3 + rng.below(8);
            j.set("at", 0.95), j.set("sag", sag), j.set("thick", 0.03), j.set("flags", flags), j.set("tall", 0.12);
            parts.back().post.push_back(j);
            has_arm = true, stiff = true;
            said = "flags on a line between poles";
            return;
        }
        if (build == "signpost") {
            // a post with arms every way, a board at the end of each
            const ThingLine p = pole(std::max(1.0, high * 1.2));
            const std::size_t at = push_stack(p);
            const int ways = 2 + rng.below(3);
            static const char* const kWays[4] = {"east", "west", "south", "north"};
            for (int i = 0; i < ways; ++i) {
                ThingLine a = make("arm", "straight", kWays[i], main_of);
                const double where = between(rng, 0.6, 0.95), lng = between(rng, 0.2, 0.45);
                a.set("long", lng), a.set("at", where), a.set("thick", 0.04), a.set("drop", 0), a.set("along", 0.6);
                parts[at].dress.push_back(a);
                ThingLine b = body("board", 0.28, 0.12, material());
                b.word = "hangs";
                b.set("tall", 0.12);
                parts[at].dress.push_back(b);
                parts[at].dress.push_back(mark_line(b.of));
            }
            has_arm = true, stiff = true;
            said = "a signpost of " + std::to_string(ways) + " arms";
            return;
        }
        if (build == "bones" || build == "horns") {
            // horns, tusks or bones on a post or a block, a pair of them by a fork that mirrors them
            if (f != "none") foot(f, wide * 0.8, high * 0.1, wide * 0.5);
            const bool on_post = rng.chance(0.5);
            ThingLine b = on_post ? pole(high * 0.5) : body("block", wide * 0.6, high * 0.3, main_of);
            const std::size_t at = push_stack(b);
            ThingLine fk = make("fork", "row");
            const double spread = rng.range(0.1, 0.4);
            fk.set("count", 2), fk.set("spread", round2(spread));
            parts[at].post.push_back(fk);
            const std::string kd = build == "horns" ? (rng.chance(0.6) ? "horn" : "tusk") : (rng.chance(0.5) ? "bone" : "tusk");
            ThingLine h = body(kd, std::max(0.1, wide * 0.5), high * 0.6, rng.chance(0.6) ? "bone" : material());
            if (h.kind == "horn" || h.kind == "tusk") h.set("way", 1);
            const std::size_t hh = push(h);
            parts[hh].fresh = true;
            said = build == "horns" ? "horns on a post" : "bones on a post";
            return;
        }
        if (build == "shrine") {
            // a little roof on its plinth, and what it shelters
            if (f != "none") foot(f, wide * 1.2, high * 0.1, wide);
            ThingLine b = body("block", std::clamp(wide * 1.1, 0.3, wmax), high * 0.3, main_of);
            const std::size_t at = push_stack(b);
            (void)at;
            ThingLine roof = body("awning", std::clamp(wide * 1.1, 0.3, wmax), high * 0.6, rng.chance(0.5) ? "cloth" : main_of);
            roof.form = rng.chance(0.6) ? "peaked" : "";
            roof.set("deep", 0);  // (as deep as it is wide, as the block under it)
            const std::size_t rf = push(roof);
            const std::string held = rng.chance(0.4) ? "orb" : rng.chance(0.5) ? "flame" : "crystal";
            ThingLine h = body(held, wide * 0.3, high * 0.25, held == "flame" ? glow_ : material());
            h.word = "holds";
            parts[rf].dress.push_back(h);
            if (held != "flame") parts[rf].dress.push_back(glow_line("whole"));
            said = "a shrine";
            return;
        }
        if (build == "frieze") {
            // a totem: bodies on one another, friezes and bands round them
            group(0.2);
            const int count = std::clamp(std::max(n, 3), 3, 9);
            const double across = rng.range(0.55, 0.85), cap_part = cp == "none" ? 0.0 : rng.range(0.06, 0.14);
            const std::size_t first = parts.size();
            bodies_of(kPillar, kAny, count, std::max(0.14, wide * across), high * (1 - cap_part) * (1.0 + 0.06 * count), 0.75, 1.3, 2.0);
            for (std::size_t i = first; i < parts.size(); ++i)
                if ((i - first) % 2 == 0) parts[i].dress.push_back(frieze_line(parts[i].line.of));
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
                const double across = rng.range(0.5, 0.85), lean = rng.range(-0.1, 0.1), lean_y = rng.range(-0.1, 0.1);
                bodies_of(kStone, kStone, 1, wide * across, high, 1, 1);
                r.lean = round2(lean), r.lean_y = round2(lean_y);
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

    // ---- monuments
    void monument(const std::string& build) {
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
                push_stack(l, false);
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
                push_stack(a);
            } else {
                ThingLine ring = body("ring", std::clamp(std::max(wide, 0.5) * across, 0.3, std::min(wmax, std::max(0.3, high - top_now()))), 1.0, main_of);
                push_stack(ring);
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
            group(1.0, 2 + rng.below(7));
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
            push_stack(p);
            const std::string kd = nth(kinds_[kHead]);
            ThingLine h = body(kd, std::clamp(wide * across, 0.3, wmax), high * (1 - part), one_material ? main_of : material());
            push(h);
            if (cp != "none" && rng.chance(0.4)) cap(cp, high * 0.08);
            said = "a great head on a thin post";
            return;
        }
        if (build == "gate" || build == "arch") {
            // a frame, and what hangs in it; an arch between two piers that a join closes
            if (build == "arch") {
                const double span = std::clamp(0.75 * r.w, 0.5, 2.6), t = std::max(0.8, high * 0.8);
                for (int i = 0; i < 2; ++i) {
                    stack_at(i == 0 ? -span / 2 : span / 2, 0);
                    ThingLine p = body(nth(kinds_[kPillar]), std::clamp(wide * 0.35, 0.1, 0.6), t, main_of);
                    push_stack(p);
                }
                ThingLine j = make("join", "arch", "", main_of);
                const double thick = between(rng, 0.08, 0.2);
                j.set("at", 1), j.set("thick", thick);
                parts.back().post.push_back(j);
                if (rng.chance(0.5)) {
                    const std::string hof = material();
                    const std::string hk = kind(kHead);
                    ThingLine h = body(hk, 0.2, 0.25, hof);
                    if (h.kind == "frame" || h.kind == "legs" || h.kind == "awning") h = body("orb", 0.18, 0.18, h.of);
                    h.word = "hangs";
                    parts.back().post.push_back(h);
                }
                has_arm = true, stiff = true;
                said = "an arch between two piers";
                return;
            }
            const double across = rng.range(1.1, 1.4), part = rng.range(0.25, 0.5), fillw = rng.range(0.4, 0.8);
            ThingLine fr = body("frame", std::clamp(wide * across, 0.4, wmax), high, main_of);
            const double room = std::max(0.1, fr.number("wide") - 2 * fr.number("thick") - 0.06);
            const int count = 1 + rng.below(2);
            std::vector<ThingLine> hung;
            for (int i = 0; i < count; ++i) {
                const std::string kd = kind(kAny);
                const std::string of = material();
                ThingLine h = body(kd == "frame" || kd == "legs" || kd == "awning" ? "ring" : kd, std::min(room, std::max(0.12, room * fillw)), high * part / count, of);
                h.word = "hangs";
                hung.push_back(h);
                if (h.kind == "banner") hung.push_back(pattern_line(of));
                if (h.kind == "board") hung.push_back(mark_line(of));
            }
            const std::size_t at = push_stack(fr);
            for (const ThingLine& h : hung) parts[at].dress.push_back(h);
            has_arm = true;
            stiff = true;
            said = "a gate, and what hangs in it";
            return;
        }
        if (build == "urn") {
            // a great urn on a plinth
            foot(f == "none" ? "plinth" : f, wide * 1.1, high * 0.12, wide);
            ThingLine u = make("part", "turned", "", main_of);
            u.set("wide", round2(std::clamp(wide * 1.05, 0.2, wmax))), u.set("tall", round2(std::max(0.3, high * 0.75)));
            u.set("foot", round2(c.foot)), u.set("belly", round2(c.belly)), u.set("neck", round2(std::max(0.25, c.neck))), u.set("lip", round2(c.lip)), u.set("shoulder", round2(c.shoulder));
            u.set("hollow", 0.7);
            push(u);
            said = "a great urn";
            return;
        }
        if (build == "fountain") {
            // a basin, a column in it, a bowl on the column from which water pours into the basin
            ThingLine b = body("basin", std::clamp(wide * 1.3, 0.4, wmax), high * 0.18, main_of);
            const std::size_t at = push_stack(b);
            parts[at].dress.push_back(liquid_line());
            parts[at].dress.back().kind = "ripple";
            ThingLine col = body(nth(kinds_[kPillar]), std::clamp(wide * 0.25, 0.06, 0.5), high * 0.55, main_of);
            push(col);
            ThingLine bowl = make("part", "turned", "", main_of);
            bowl.set("wide", round2(std::clamp(wide * 0.6, 0.12, wmax))), bowl.set("tall", round2(std::max(0.06, high * 0.12))), bowl.set("foot", 0.3), bowl.set("belly", 1), bowl.set("hollow", 0.8);
            const std::size_t bw = push(bowl);
            parts[bw].dress.push_back(liquid_line());
            parts[bw].dress.push_back(moves_line("pour"));
            said = "a fountain that pours into its basin";
            return;
        }
        if (build == "kiln") {
            // a dome on a drum, a door that glows, smoke from its top
            const std::string of = rng.chance(0.5) ? "brick" : main_of;
            ThingLine d = make("part", "drum", "", of);
            d.set("wide", round2(std::clamp(wide * 1.2, 0.3, wmax))), d.set("tall", round2(std::max(0.2, high * 0.35)));
            const std::size_t at = push_stack(d);
            ThingLine door = make("glow", "slot", "", glow_);
            door.set("at", 0), door.set("tall", round2(std::max(0.1, high * 0.2))), door.set("wide", round2(std::max(0.08, wide * 0.3)));
            parts[at].dress.push_back(door);
            ThingLine dome = make("part", "cap", "", of);
            dome.set("wide", d.number("wide")), dome.set("tall", round2(d.number("wide") / 2));
            push(dome);
            ThingLine chimney = make("part", "drum", "", of);
            chimney.set("wide", round2(std::max(0.06, wide * 0.18))), chimney.set("tall", round2(std::max(0.1, high * 0.2)));
            const std::size_t ch = push(chimney);
            parts[ch].dress.push_back(moves_line("smoke"));
            said = "a kiln";
            return;
        }
        if (build == "boulder") {
            // a great boulder with a door
            ThingLine b = make("part", "turned", "", main_of);
            b.set("wide", round2(std::clamp(wide * 1.3, 0.3, wmax))), b.set("tall", round2(std::max(0.3, high * 0.6))), b.set("foot", 0.8), b.set("belly", 0.4), b.set("neck", 0.45),
                b.set("lip", 0), b.set("shoulder", 0.15);
            const std::size_t at = push_stack(b);
            ThingLine door = make("panel", "hatch");
            const double cell = between(rng, 0.2, 0.4);
            door.set("cell", cell);
            parts[at].dress.push_back(door);
            if (rng.chance(0.5)) parts[at].dress.push_back(glow_line("slot"));
            said = "a boulder with a door";
            return;
        }
        if (build == "colossus") {
            // a figure on legs that stand apart, its body and head on them, its arms held out; pillars of its own at its sides
            ThingLine legs = make("part", "legs", "splay", main_of);
            const double count = 2 + rng.below(3), thick = rng.range(0.06, 0.14);
            const double lw = std::clamp(wide * 0.9, 0.2, wmax);
            legs.set("count", count), legs.set("wide", round2(lw)), legs.set("top", round2(lw * 0.5)), legs.set("tall", round2(std::max(0.3, high * 0.4))), legs.set("thick", round2(thick));
            push_stack(legs, false);
            ThingLine torso = body(nth(kinds_[kHolder]), std::clamp(lw * 0.8, 0.15, wmax), high * 0.35, main_of);
            const std::size_t at = push(torso);
            ThingLine head = body(nth(kinds_[kHead]), std::clamp(wide * 0.45, 0.1, wmax), high * 0.2, one_material ? main_of : material());
            push(head);
            const std::string limb = arm == "none" ? "bend" : arm;
            arm_on(at, limb, "both", std::max(0.2, wide * 0.4), {});
            if (r.w >= 2) {
                const double span = std::clamp(0.4 * r.w, 0.4, 1.3);
                for (const double x : {-span, span}) {
                    stack_at(x, 0);
                    ThingLine p = body(nth(kinds_[kPillar]), std::clamp(wide * 0.25, 0.08, 0.5), high * 0.5, main_of);
                    push_stack(p);
                }
            }
            said = "a colossus of many stacks";
            stiff = true;
            return;
        }
        if (build == "orrery") {
            // a ring that turns round an orb, on a post
            const ThingLine p = pole(std::max(0.5, high * 0.45));
            push_stack(p);
            ThingLine ring = make("part", "wheel", "spoked", rng.chance(0.5) ? "brass" : main_of);
            const double spokes = 3 + rng.below(4);
            ring.set("wide", round2(std::clamp(wide * 1.3, 0.3, wmax))), ring.set("flat", 1), ring.set("deep", 0.04), ring.set("spokes", spokes), ring.set("thick", 0.04);
            const std::size_t at = push(ring);
            parts[at].dress.push_back(moves_line("turn"));
            ThingLine orb = body("orb", std::clamp(wide * 0.5, 0.1, 1.0), 0.5, rng.chance(0.5) ? "glass" : material());
            orb.set("floats", 0.05);
            const std::size_t o = push(orb);
            parts[o].dress.push_back(glow_line("whole"));
            said = "rings that turn round an orb";
            return;
        }
        if (build == "tree") {
            // a trunk that forks, and forks again: what grows at its ends
            const ThingLine trunk = pole(std::max(0.5, high * 0.4));
            const std::size_t t = push_stack(trunk);
            ThingLine fk = make("fork", rng.chance(0.7) ? "row" : "ring");
            const double count = 2 + rng.below(2), spread = rng.range(0.15, 0.4), fallw = rng.range(0.0, 0.4);
            fk.set("count", count), fk.set("spread", round2(spread)), fk.set("fall", round2(fallw));
            parts[t].post.push_back(fk);
            ThingLine limb = body("post", 0.25, std::max(0.2, high * 0.25), main_of);
            const std::size_t l1 = push(limb);
            parts[l1].fresh = true;
            if (rng.chance(0.6)) {
                ThingLine fk2 = make("fork", "row");
                const double spread2 = rng.range(0.08, 0.2);
                fk2.set("count", 2), fk2.set("spread", round2(spread2));
                parts[l1].post.push_back(fk2);
                ThingLine twig = body("post", 0.2, std::max(0.15, high * 0.15), main_of);
                const std::size_t l2 = push(twig);
                parts[l2].fresh = true;
            }
            const std::string end = rng.chance(0.4) ? "orb" : rng.chance(0.5) ? "crystal" : "flame";
            ThingLine e = body(end, std::max(0.08, wide * 0.3), std::max(0.1, high * 0.12), end == "flame" ? glow_ : material());
            const std::size_t at = push(e);
            if (end != "flame" && rng.chance(0.5)) parts[at].dress.push_back(glow_line("whole"));
            said = "a tree of forks";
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

    // ---- machinery
    void machinery(const std::string& build) {
        const std::string f = nth(feet_);
        r.takes = "both";  // (pipes and conduits run on into machinery, as into the machines it stands in for)
        if (build == "grammar") {
            made("machine");
            r.takes.clear();
            return;
        }
        const double span = std::clamp(0.35 * r.w, 0.25, 1.2);
        if (build == "engine") {
            // a bed, a cylinder that lies on it, and a flywheel that turns: two stacks
            stack_at(-span * 0.4, 0);
            ThingLine bed = body("block", std::clamp(wide * 0.9, 0.3, wmax * 0.6), high * 0.2, main_of);
            push_stack(bed);
            ThingLine cyl = body("lying", std::clamp(wide * 0.8, 0.2, wmax * 0.55), high * 0.4, material());
            const std::size_t at = push(cyl);
            parts[at].dress.push_back(band_line(0.1));
            if (rng.chance(0.5)) parts[at].dress.push_back(moves_line("steam"));
            stack_at(span * 0.6, 0.05);
            ThingLine wheel = make("part", "wheel", "spoked", material());
            const double spokes = 3 + rng.below(6);
            wheel.set("wide", round2(std::clamp(high * 0.9, 0.3, std::min(2.0, wmax * 0.7)))), wheel.set("spokes", spokes), wheel.set("deep", 0.12), wheel.set("thick", 0.08);
            const std::size_t w = push_stack(wheel);
            parts[w].dress.push_back(moves_line("turn"));
            said = "an engine with a flywheel that turns";
            return;
        }
        if (build == "mill") {
            // a tower, and on it a wheel of vanes or sails that turns
            if (f != "none") foot(f, wide, high * 0.1, wide * 0.6);
            ThingLine tower = body(nth(kinds_[kPillar]), std::clamp(wide * 0.6, 0.15, wmax), high * 0.7, main_of);
            push_stack(tower);
            const bool vaned = rng.chance(0.6);
            const std::string vof = rng.chance(0.5) ? "cloth" : material();
            ThingLine vanes = make("part", "wheel", vaned ? "vanes" : "spoked", vof);
            const double spokes = 3 + rng.below(4);
            vanes.set("wide", round2(std::clamp(high * 0.7, 0.3, std::min(2.4, wmax)))), vanes.set("spokes", spokes), vanes.set("deep", 0.05), vanes.set("hub", 0.08);
            const std::size_t at = push(vanes);
            parts[at].dress.push_back(moves_line("turn"));
            said = "a mill whose wheel turns";
            return;
        }
        if (build == "press" || build == "loom") {
            // a frame, and what hangs in it: a press that rises and falls, the warp of a loom that waves
            ThingLine fr = body("frame", std::clamp(wide * 1.2, 0.4, wmax), std::max(0.6, high), main_of);
            const std::size_t at = push_stack(fr);
            const double room = std::max(0.12, fr.number("wide") - 2 * fr.number("thick") - 0.06);
            // (what hangs in it: the weight of a press, the warp of a loom, as the craft has them)
            const std::string weight = pick(rng, {{"block", 2}, {"drum", 1}, {"slab", 1}, {"pile", 1}, {"lying", 1}});
            const std::string warp = pick(rng, {{"net", 3}, {"sail", 1}, {"banner", 1}, {"board", 1}, {"plate", 1}});
            const std::string of = rng.chance(0.5) ? "cloth" : material();
            ThingLine h = build == "press" ? body(weight, room * 0.8, high * 0.3, of) : body(warp, room * 0.9, high * 0.6, of);
            h.word = "hangs";
            parts[at].dress.push_back(h);
            parts[at].dress.push_back(moves_line(build == "press" ? "swing" : "wave"));
            if (build == "press") {
                stack_at(0, 0.1);
                ThingLine b = body("basin", room * 0.9, high * 0.15, main_of);
                const std::size_t bs = push_stack(b);
                parts[bs].dress.push_back(liquid_line());
            }
            has_arm = true, stiff = true;
            said = build == "press" ? "a press" : "a loom";
            return;
        }
        if (build == "pump") {
            // a body with a spout that pours into a basin beside it
            stack_at(-span * 0.3, 0);
            ThingLine b = body(nth(kinds_[kHolder]), std::clamp(wide * 0.6, 0.15, wmax * 0.5), high * 0.7, main_of);
            const std::size_t at = push_stack(b);
            ThingLine spout = make("part", "turned", "", main_of);
            spout.set("wide", round2(std::clamp(wide * 0.3, 0.08, 0.4))), spout.set("tall", 0.1), spout.set("belly", 1), spout.set("hollow", 0.7);
            const std::size_t s = push(spout, false);
            parts[s].dress.push_back(moves_line("pour"));
            (void)at;
            stack_at(span * 0.6, 0.1);
            ThingLine basin = body("basin", std::clamp(wide * 0.7, 0.2, wmax * 0.5), high * 0.15, main_of);
            const std::size_t bs = push_stack(basin);
            parts[bs].dress.push_back(liquid_line());
            said = "a pump that pours into a basin";
            return;
        }
        if (build == "crane") {
            // a mast and a long arm, a hook that swings from it
            const ThingLine mast = pole(std::max(1.0, high * 1.4));
            const std::size_t at = push_stack(mast);
            ThingLine hook = body("cage", 0.12, 0.15, "iron");
            const std::string side = side_of(false);
            arm_on(at, arm == "none" ? "straight" : arm, side, std::clamp(wide * 1.2, 0.3, 1.2), {hook, moves_line("swing")});
            for (ThingLine& l : parts[at].dress)
                if (l.word == "arm") l.set("drop", round2(std::max(0.2, high * 0.4)));
            said = "a crane, a hook that swings";
            stiff = true;
            return;
        }
        // a drill: a frame of legs, a shaft, a coil or a cone that turns
        ThingLine legs = make("part", "legs", "splay", main_of);
        const double count = 3 + rng.below(2);
        legs.set("count", count), legs.set("wide", round2(std::clamp(wide, 0.3, wmax))), legs.set("top", round2(std::clamp(wide * 0.2, 0.06, wmax))), legs.set("tall", round2(std::max(0.4, high * 0.7)));
        push_stack(legs, false);
        ThingLine bit = rng.chance(0.5) ? body("coil", std::clamp(wide * 0.3, 0.08, 0.5), high * 0.4, material()) : body("taper", std::clamp(wide * 0.3, 0.08, 0.5), high * 0.4, material());
        if (bit.kind == "taper") bit.form.clear(), bit.set("top", 0);
        const std::size_t at = push(bit);
        parts[at].dress.push_back(moves_line("turn"));
        said = "a drill that turns";
    }

    // ---- vessels of the yards
    void vessel(const std::string& build) {
        r.takes = "pipe";
        const double span = std::clamp(0.35 * r.w, 0.25, 1.2);
        if (build == "boiler") {
            // a firebox, a drum that lies on it, a gauge, the door of the fire; a stack that smokes at its end; steam from a valve
            stack_at(-span * 0.2, 0);
            ThingLine box = body("block", std::clamp(wide * 1.1, 0.4, wmax * 0.8), high * 0.3, rng.chance(0.5) ? "brick" : main_of);
            const std::size_t fb = push_stack(box);
            ThingLine door = make("glow", "pane", "", glow_);
            door.set("at", 0.2), door.set("wide", 0.3), door.set("tall", round2(std::max(0.08, high * 0.12)));
            parts[fb].dress.push_back(door);
            ThingLine drum = body("lying", std::clamp(wide * 1.05, 0.4, wmax * 0.8), high * 0.5, material());
            drum.form.clear();
            const std::size_t d = push(drum);
            parts[d].dress.push_back(band_line(0.15)), parts[d].dress.push_back(band_line(0.85));
            ThingLine gauge = make("gauge", "", "", "brass");
            gauge.set("at", 0.5), gauge.set("size", 0.16);
            parts[d].dress.push_back(gauge);
            ThingLine valve = make("part", "drum", "", "brass");
            valve.set("wide", 0.06), valve.set("tall", 0.08);
            const std::size_t v = push(valve, false);
            parts[v].dress.push_back(moves_line("steam"));
            stack_at(span * 0.8, -0.1);
            ThingLine chimney = make("part", "drum", "", rng.chance(0.5) ? "iron" : main_of);
            chimney.set("wide", round2(std::clamp(wide * 0.18, 0.06, 0.3))), chimney.set("tall", round2(std::clamp(high * 1.8, 0.8, 3.5)));
            const std::size_t ch = push_stack(chimney);
            parts[ch].dress.push_back(moves_line("smoke"));
            said = "a boiler";
            return;
        }
        if (build == "tank") {
            // a drum on legs, banded, a ladder up it and a rail round its top, under a cap
            ThingLine legs = make("part", "legs", "splay", "iron");
            const double tw = std::clamp(wide * 1.1, 0.4, wmax);
            legs.set("count", 4), legs.set("wide", round2(tw)), legs.set("top", round2(tw * 0.9)), legs.set("tall", round2(std::max(0.3, high * 0.35))), legs.set("thick", 0.05);
            push_stack(legs, false);
            ThingLine body_ = body(rng.chance(0.7) ? "drum" : "block", tw, std::max(0.4, high * 0.8), main_of);
            const std::size_t at = push(body_);
            parts[at].dress.push_back(band_line(0.3)), parts[at].dress.push_back(band_line(0.7));
            ThingLine ladder = make("ladder", "", "", "iron");
            parts[at].dress.push_back(ladder);
            ThingLine rail = make("rail", "", "", "iron");
            const double posts = 6 + rng.below(8);
            rail.set("tall", 0.16), rail.set("posts", posts);
            parts[at].dress.push_back(rail);
            said = "a tank on legs";
            return;
        }
        if (build == "vat" || build == "cistern") {
            // a wide vessel of a liquid; a cistern that pours
            const bool vat = build == "vat";
            if (!vat) foot("plinth", wide * 1.1, high * 0.1, wide);
            ThingLine b = body(vat ? (rng.chance(0.5) ? "basin" : "drum") : "block", std::clamp(wide * 1.25, 0.4, wmax), high * (vat ? 0.5 : 0.8), main_of);
            if (b.kind == "drum") b.set("hollow", 0.85);
            const std::size_t at = push_stack(b);
            if (b.kind != "block") parts[at].dress.push_back(liquid_line());
            parts[at].dress.push_back(band_line(0.2));
            if (!vat) parts[at].dress.push_back(moves_line("drip"));
            if (vat) parts[at].dress.push_back(make("ladder", "", "", "boards"));
            said = vat ? "a vat" : "a cistern that drips";
            return;
        }
        if (build == "still") {
            // a pot under a dome or a cone, a pipe from it (a crook, a bend, a curl) to a coil or a drum that cools it
            const std::string pk = pick(rng, {{"turned", 3}, {"drum", 1}, {"lying", 1}});
            const std::string lid = pick(rng, {{"dome", 2}, {"cone", 1}, {"finial", 1}});
            const std::string pipe = pick(rng, {{"crook", 2}, {"bend", 1}, {"curl", 1}});
            const std::string cooler = pick(rng, {{"coil", 3}, {"drum", 1}, {"turned", 1}});
            const std::string metal = rng.chance(0.7) ? "copper" : main_of;
            stack_at(-span * 0.4, 0);
            ThingLine pot = body(pk, std::clamp(wide * 0.7, 0.2, wmax * 0.5), high * 0.5, metal);
            const std::size_t at = push_stack(pot);
            ThingLine dome = make("part", "cap", lid == "dome" ? "" : lid, metal);
            dome.set("wide", round2(std::max(0.08, top_width(pot) * 1.1))), dome.set("tall", round2(std::max(0.06, top_width(pot) * 0.5)));
            push(dome);
            arm_on(at, pipe, "east", std::max(0.2, span * 0.8), {});
            stack_at(span * 0.6, 0.05);
            ThingLine coil = body(cooler, std::clamp(wide * 0.45, 0.1, wmax * 0.4), high * 0.6, metal);
            if (cooler == "coil") coil.form.clear();
            push_stack(coil);
            said = "a still";
            return;
        }
        // a kettle on legs over a fire
        ThingLine fire = body("flame", std::clamp(wide * 0.4, 0.06, 0.4), high * 0.25, glow_);
        push_stack(fire, false);
        stack_at(0, 0);
        ThingLine legs = make("part", "legs", "splay", "iron");
        legs.set("count", 3), legs.set("wide", round2(std::clamp(wide, 0.3, wmax))), legs.set("top", round2(std::clamp(wide * 0.6, 0.1, wmax))), legs.set("tall", round2(std::max(0.3, high * 0.4)));
        push_stack(legs, false);
        ThingLine kettle = body("turned", std::clamp(wide * 0.7, 0.15, wmax), high * 0.4, main_of);
        kettle.set("hollow", 0.6);
        const std::size_t at = push(kettle);
        parts[at].dress.push_back(moves_line("steam"));
        said = "a kettle on legs over a fire";
    }

    // ---- instruments of the yards
    void instrument(const std::string& build) {
        r.takes = "conduit";
        if (build == "console") {
            // a desk whose slope holds screens and keys
            ThingLine d = body("desk", std::clamp(wide * 1.5, 0.4, wmax), std::max(0.6, high), main_of);
            const std::size_t at = push_stack(d);
            ThingLine screen = make("screen", rng.chance(0.4) ? "text" : rng.chance(0.5) ? "trace" : "grid", "", glow_);
            screen.set("at", 0.7), screen.set("wide", 0.8), screen.set("tall", 0.45);
            parts[at].dress.push_back(screen);
            ThingLine keys = make("keys", "", "", glow_);
            const double rows = 1 + rng.below(3);
            keys.set("rows", rows), keys.set("at", 0.05);
            parts[at].dress.push_back(keys);
            if (rng.chance(0.4)) {
                ThingLine g = make("gauge", "", "", "brass");
                g.set("at", 0.4), g.set("size", 0.12);
                parts[at].dress.push_back(g);
            }
            said = "a console";
            return;
        }
        if (build == "rack") {
            // cabinets in a row, each with a bank of lights that scrolls
            group(1.0, std::clamp(r.w + 1, 2, 4), "row");
            ThingLine cab = body("block", std::clamp(wide, 0.2, wmax), std::max(0.8, high * 1.2), main_of);
            const std::size_t at = push_stack(cab);
            ThingLine bank = make("bank", "", "", glow_);
            const double rows = 4 + rng.below(10), rule = rng.chance(0.5) ? 30 : 110;
            bank.set("rows", rows), bank.set("rule", rule), bank.set("at", 0.6), bank.set("wide", 0.7);
            parts[at].dress.push_back(bank);
            said = "a rack of cabinets with banks of lights";
            return;
        }
        if (build == "antenna") {
            // a mast, a dish on it, a light that blinks
            const bool lattice = rng.chance(0.5);
            if (lattice) {
                ThingLine legs = make("part", "legs", "splay", "iron");
                legs.set("count", 4), legs.set("wide", round2(std::clamp(wide, 0.3, wmax))), legs.set("top", 0.08), legs.set("tall", round2(std::max(1.0, high * 1.5))), legs.set("thick", 0.03);
                push_stack(legs, false);
            } else {
                push_stack(pole(std::max(1.0, high * 1.5)));
            }
            ThingLine dish = body("dish", std::clamp(wide * 1.1, 0.3, std::min(1.4, wmax)), 0.5, material());
            push(dish);
            ThingLine light = body(rng.chance(0.5) ? "spark" : "orb", 0.1, 0.1, "glass");
            if (light.kind == "spark") light.of = glow_;
            const std::size_t at = push(light);
            if (light.kind == "orb") parts[at].dress.push_back(glow_line("whole"));
            parts[at].dress.push_back(moves_line("pulse"));
            said = "an antenna with a dish";
            return;
        }
        if (build == "coil") {
            // a coil of wire on a drum, a ring on it, arcs that leap from its top
            ThingLine base = body("drum", std::clamp(wide * 0.8, 0.2, wmax), high * 0.25, main_of);
            push_stack(base);
            ThingLine coil = body("coil", std::clamp(wide * 0.6, 0.15, wmax), high * 0.7, rng.chance(0.6) ? "copper" : "brass");
            coil.form.clear();
            push(coil);
            ThingLine top = body(rng.chance(0.5) ? "orb" : "wheel", std::clamp(wide * 0.7, 0.15, wmax), 0.2, main_of);
            if (top.kind == "wheel") top.set("flat", 1), top.form = "solid";
            const std::size_t at = push(top);
            parts[at].dress.push_back(moves_line("arcs"));
            said = "a coil that throws arcs";
            return;
        }
        if (build == "dial" || build == "lens") {
            // a great dial on a stand; a lens in a ring on legs, that glows
            foot(rng.chance(0.5) ? "legs" : "plinth", wide * 0.7, high * 0.4, wide * 0.3);
            if (build == "dial") {
                ThingLine plate = make("part", "plate", "round", material());
                plate.set("wide", round2(std::clamp(wide, 0.2, wmax))), plate.set("tall", round2(std::clamp(wide, 0.2, 2.0)));
                const std::size_t at = push(plate);
                ThingLine g = make("gauge", "", "", main_of);
                g.set("at", 0.5), g.set("size", round2(std::clamp(wide * 0.8, 0.1, 0.6)));
                parts[at].dress.push_back(g);
                said = "a great dial";
            } else {
                ThingLine ring = make("part", "ring", "", main_of);
                ring.set("wide", round2(std::clamp(wide, 0.2, wmax))), ring.set("thick", round2(std::max(0.03, wide * 0.12)));
                const std::size_t at = push(ring);
                ThingLine lens = make("holds", "orb", "", "glass");
                lens.set("wide", round2(std::max(0.06, ring.number("wide") - 2 * ring.number("thick") - 0.04)));
                parts[at].dress.push_back(lens);
                parts[at].dress.push_back(glow_line("whole"));
                said = "a lens in a ring";
            }
            return;
        }
        if (build == "orrery" || build == "beacon") {
            if (build == "orrery") monument("orrery");
            else light("beacon");
            return;
        }
        monument("orrery");
    }

    // ---- carts and stalls
    void cart(const std::string& build) {
        double span = std::clamp(0.4 * r.w, 0.25, 1.2);
        const double deep = std::min(deep_max * 0.4, 0.5);
        if (build == "stall") {
            // a counter under an awning, goods on it
            ThingLine counter = body("block", std::clamp(wide * 0.9, 0.3, wmax), high * 0.4, main_of);
            push_stack(counter);
            const std::string gof = material();
            const std::string gk = cargo();
            ThingLine goods = body(gk, std::clamp(wide * 0.6, 0.2, wmax), high * 0.2, gof);
            push(goods);
            stack_at(0, 0);
            ThingLine awning = body("awning", std::clamp(wide * 1.2, 0.4, wmax), std::max(0.8, high * 0.9), rng.chance(0.6) ? "cloth" : material());
            const std::size_t at = push_stack(awning);
            if (rng.chance(0.4)) parts[at].dress.push_back(moves_line("wave"));
            said = "a stall under an awning";
            stiff = true;
            return;
        }
        if (build == "sledge" || build == "litter") {
            // a body on runners; a cabin carried on poles
            const bool litter = build == "litter";
            for (const double y : {-deep / 2, deep / 2}) {
                stack_at(0, y);
                const std::string rk = pick(rng, {{"lying", 3}, {"bone", 1}, {"slab", 1}});
                ThingLine runner = make("part", rk, rk == "lying" ? (litter ? "capsule" : "drum") : rk == "bone" ? "lying" : "", litter ? "boards" : main_of);
                // (a slab or a drum that lies is as long as it is wide; a bone that lies, as long as it is tall)
                if (rk == "bone") runner.set("wide", 0.08), runner.set("tall", round2(std::clamp(wide * 1.5, 0.4, wmax)));
                else runner.set("wide", round2(std::clamp(wide * 1.5, 0.4, wmax))), runner.set("tall", 0.06);
                push_stack(runner, false);
            }
            stack_at(0, 0);
            ThingLine body_ = body(litter ? "block" : cargo(), std::clamp(wide, 0.3, wmax * 0.8), high * 0.5, main_of);
            ThingLine raise = make("part", "slab", "", main_of);
            raise.set("wide", round2(std::clamp(wide, 0.3, wmax * 0.8))), raise.set("tall", 0.06);
            push_stack(raise, false);
            push(body_);
            if (litter) {
                ThingLine roof = body("awning", std::clamp(wide * 1.05, 0.3, wmax), high * 0.4, "cloth");
                push(roof);
            }
            said = litter ? "a litter" : "a sledge";
            stiff = true;
            return;
        }
        // a barrow on one wheel under its body, at times several of them together
        const bool one_wheel = (build == "barrow" || build == "cart") && rng.chance(0.35);
        if (one_wheel) {
            group(0.7);
            const double wheel = std::clamp(std::min(high * 0.4, wmax * 0.8), 0.12, 0.8);
            const std::string wof = material();
            const bool spoked = rng.chance(0.6);
            ThingLine w = make("part", "wheel", spoked ? "spoked" : "solid", wof);
            const double spokes = 3 + rng.below(8);
            w.set("wide", round2(wheel)), w.set("spokes", spokes), w.set("deep", 0.06), w.set("thick", 0.04);
            push_stack(w);
            const std::string bk = pick(rng, {{"block", 2}, {"basin", 1}, {"drum", 1}, {"cage", 1}, {"turned", 1}});
            ThingLine box = body(bk, std::clamp(wide, 0.2, wmax), std::max(0.12, high * 0.35), main_of);
            push(box);
            const std::string lof = material();
            const std::string lk = cargo();
            ThingLine load = body(lk, std::clamp(wide * 0.7, 0.1, wmax), high * 0.3, lof);
            push(load);
            said = members > 1 ? "barrows on one wheel" : "a barrow on one wheel";
            return;
        }
        // a cart, a barrow, a wagon: a body on wheels (within its ground)
        const bool barrow = build == "barrow", wagon = build == "wagon";
        const double wheel = std::clamp(std::min(high * 0.5, 0.45 * r.w), 0.16, 1.2);
        span = std::min(span, std::max(0.05, 0.5 * r.w - wheel / 2 - 0.06));
        const std::vector<double> xs = barrow ? std::vector<double>{span * 0.6} : wagon ? std::vector<double>{-span, span} : std::vector<double>{-span * 0.9, span * 0.9};
        const std::vector<double> ys = wagon ? std::vector<double>{-deep / 2, deep / 2} : std::vector<double>{deep / 2};
        for (const double y : ys)
            for (const double x : xs) {
                stack_at(x, y);
                const std::string wof = material();
                const bool spoked = rng.chance(0.7);
                ThingLine w = make("part", "wheel", spoked ? "spoked" : "solid", wof);
                const double spokes = 4 + rng.below(6);
                w.set("wide", round2(wheel)), w.set("spokes", spokes), w.set("deep", 0.06), w.set("thick", 0.05);
                push_stack(w, false);
            }
        stack_at(barrow ? -span * 0.2 : 0, 0);
        ThingLine axle = make("part", "post", "square", main_of);
        axle.set("wide", 0.06), axle.set("tall", round2(wheel * 0.5));
        push_stack(axle, false);
        // its body: a box most often; a tub, a drum, a cage
        const std::string bk = pick(rng, {{"block", 4}, {"basin", 1}, {"drum", 1}, {"cage", 1}});
        ThingLine box = make("part", bk, bk == "basin" ? "square" : "", main_of);
        box.set("wide", round2(std::clamp(2 * span + wheel * 0.2, 0.3, wmax))), box.set("tall", round2(std::max(0.15, high * 0.4)));
        if (bk == "block" || bk == "basin") box.set("deep", round2(std::max(0.2, deep * 1.2)));
        if (bk == "drum" && rng.chance(0.5)) box.set("hollow", 0.8);
        const std::size_t at = push(box);
        // (a tub or an open drum on wheels carries water, at times)
        const bool water = (bk == "basin" || box.number("hollow") > 0) && rng.chance(0.6);
        if (water) fill(at);
        if (bk == "block") {
            ThingLine p = make("panel", rng.chance(0.5) ? "battens" : "panel");
            p.set("cell", 0.3);
            parts[at].dress.push_back(p);
        }
        ThingLine shafts = make("arm", "straight", barrow ? "west" : "south", main_of);
        shafts.set("long", round2(std::clamp(wide * 0.6, 0.2, 0.8))), shafts.set("at", 0.2), shafts.set("thick", 0.04);
        parts[at].dress.push_back(shafts);
        // (the shafts end in a tip, if the craft's arms do)
        const std::string tip = pick_any(c.tips, tip_kinds());
        const bool tipped = rng.chance(c.tipped);
        if (tipped && tip != "none") {
            ThingLine t = make("tip", tip, "", main_of);
            t.set("size", 0.08);
            parts[at].dress.push_back(t);
        }
        // its load: a cover over a wagon; else anything of the craft's, at times set aside or toward its front
        const double aside = c.aside > 0 && rng.chance(c.aside) ? rng.range(-0.12, 0.12) : 0.0;
        const bool toward = rng.chance(0.3);
        if (wagon) {
            ThingLine cover = body("awning", box.number("wide"), high * 0.5, "cloth");
            cover.form = "peaked";
            push(cover);
        } else {
            const std::string lof = material();
            const std::string lk = cargo();
            ThingLine load = body(lk, std::clamp(2 * span * 0.8, 0.2, wmax), high * 0.3, lof);
            if (aside != 0) load.set(toward ? "toward" : "aside", round2(aside));
            push(load);
        }
        // a cart stands askew at times
        const double askew = rng.range(-1.0, 1.0);
        if (c.lean > 0 && rng.chance(c.lean * 0.5)) r.lean = round2(std::clamp(askew * 0.06, -0.06, 0.06)), r.lean_y = round2(askew * 0.03);
        has_arm = true, stiff = true;
        said = barrow ? "a barrow" : wagon ? "a wagon on four wheels" : "a cart on two wheels";
    }

    // ---- the dress of the craft: bands, studs, a frieze, a pattern, panels, lugs
    std::vector<std::size_t> bodies() const {
        std::vector<std::size_t> out;
        for (std::size_t i = 0; i < parts.size(); ++i)
            if (parts[i].body) out.push_back(i);
        return out;
    }
    // a line that dresses the part itself: before what it holds out or holds (whose lines dress what hangs or is held)
    static bool limb_line(const ThingLine& l) { return l.word == "arm" || l.word == "holds" || l.word == "hangs" || l.word == "tip" || l.word == "branch"; }
    static void own_dress(Part& p, const ThingLine& l) {
        std::size_t at = 0;
        while (at < p.dress.size() && !limb_line(p.dress[at])) ++at;
        p.dress.insert(p.dress.begin() + static_cast<std::ptrdiff_t>(at), l);
    }
    // what a part holds in its mouth already: a plant, a liquid, a fire, a part (one of them at a time)
    static bool filled(const Part& p) {
        for (const ThingLine& d : p.dress)
            if (d.word == "plant" || d.word == "liquid" || d.word == "holds" || (d.word == "glow" && d.kind == "fire")) return true;
        return false;
    }
    void dress() {
        const std::vector<std::size_t> bodies_ = bodies();
        if (bodies_.empty()) return;
        const auto body_at = [&](int which) -> Part& { return parts[bodies_[static_cast<std::size_t>(which) % bodies_.size()]]; };
        const int count = static_cast<int>(bodies_.size());
        const int bands = c.bands_lo + rng.below(c.bands_hi - c.bands_lo + 1);
        for (int i = 0; i < bands; ++i) {
            Part& p = body_at(rng.below(count));
            const std::string of = accent(p.line.of);
            ThingLine l = make("band", "", "", of);
            const double at = between(rng, 0.05, 0.95), tall = between(rng, 0.03, 0.09);
            l.set("at", at), l.set("tall", tall);
            own_dress(p, l);
        }
        for (int i = 0; i < count; ++i) {
            Part& p = body_at(i);
            if (rng.chance(c.studs)) {
                const std::string of = accent(p.line.of);
                ThingLine l = make("studs", "", "", of);
                const double at = between(rng, 0.1, 0.9), every = between(rng, 0.07, 0.2);
                l.set("at", at), l.set("every", every);
                own_dress(p, l);
            }
            if (rng.chance(c.pattern)) own_dress(p, pattern_line(p.line.of));
            // a mark on a front, at times: where the craft patterns its parts, more often
            const bool shows = rng.chance(0.05 + 0.3 * c.pattern);
            bool marked = false;
            for (const ThingLine& l : p.dress) marked = marked || l.word == "mark";
            const bool front = p.line.kind == "block" || p.line.kind == "slab" || p.line.kind == "board" || p.line.kind == "plate" || (p.line.kind == "taper" && p.line.form == "pyramid");
            if (shows && front && !marked) own_dress(p, mark_line(p.line.of));
            const std::string panel = pick(rng, or_else(c.panels, {{"none", 1}}));
            const bool anyway = rng.chance(0.25);
            if (panel != "none" && (p.line.kind == "block" || anyway)) {
                ThingLine l = make("panel", panel);
                const double pc = between(rng, 0.12, 0.4);
                if (rng.chance(0.5)) l.set("rule", c.rule), l.set("start", start_), l.free = c.free;
                l.set("cell", pc);
                own_dress(p, l);
            }
        }
        bool frieze = false;
        for (const std::string& on : c.frieze_on) frieze = frieze || on == r.role;
        for (const ThingLine& l : body_at(0).dress) frieze = frieze && l.word != "frieze";
        if (frieze) own_dress(body_at(0), frieze_line(body_at(0).line.of));
        const std::string lugs = pick(rng, or_else(c.lugs, {{"none", 1}}));
        const bool held = role_ == 0 || rng.chance(0.3);
        if (lugs != "none" && held) {
            Part& p = body_at(0);
            const int side = rng.below(10);
            const std::string of = accent("");
            ThingLine l = make("lugs", lugs, side < 7 ? "both" : side == 7 ? "east" : "west", of);
            const double at = between(rng, 0.45, 0.92), size = between(rng, 0.08, 0.2);
            l.set("at", at), l.set("size", size);
            own_dress(p, l);
        }
    }

    // ---- now and then, whatever the role and its build, anything of the whole space: a part that another holds, a dress of
    // any kind, the thing in a group of its like, a shelter over it (so every role takes, at times, what its builds
    // seldom take)
    void anything() {
        if (parts.empty()) return;
        const bool holds = rng.chance(0.12), dressed = rng.chance(0.25), grouped = rng.chance(role_ >= 4 ? 0.3 : 0.07), shelter = rng.chance(0.08), wet = rng.chance(0.15);
        const int which = rng.below(static_cast<int>(dress_words().size())), at_random = rng.below(64), how = rng.below(3);
        if (holds) hold_one(at_random);
        // a liquid in what is open above and holds nothing else
        if (wet)
            for (std::size_t i = 0; i < parts.size(); ++i)
                if (parts[i].body && parts[i].line.number("hollow") > 0 && !filled(parts[i])) {
                    fill(i);
                    break;
                }
        if (dressed) any_dress(which, at_random);
        if (grouped) regroup();
        if (shelter && members == 1) shelter_over(how);
    }
    // a part that a hollow part, a basin or a cage holds: a small one of the craft's kinds
    void hold_one(int at_random) {
        std::vector<std::size_t> holders;
        for (std::size_t i = 0; i < parts.size(); ++i) {
            const ThingLine& l = parts[i].line;
            if (parts[i].body && !filled(parts[i]) && parts[i].post.empty() && (hollow_able(l) || l.kind == "basin" || l.kind == "cage")) holders.push_back(i);
        }
        if (holders.empty()) return;
        Part& p = parts[holders[static_cast<std::size_t>(at_random) % holders.size()]];
        const std::string kd0 = kind(kAny);
        const std::string kd = kd0 == "frame" || kd0 == "legs" || kd0 == "awning" || kd0 == "net" || kd0 == "sail" || kd0 == "desk" || kd0 == "basin" ? "orb" : kd0;
        const double w = std::max(0.06, std::max(0.1, top_width(p.line)) * rng.range(0.3, 0.7));
        const double t = std::max(0.06, height_of(p.line) * rng.range(0.3, 0.8));
        const std::string of = material();
        if (wants_open(p.line) && p.line.number("hollow") <= 0) p.line.set("hollow", 0.8);
        ThingLine h = body(kd, w, t, of);
        h.word = "holds";
        p.dress.push_back(h);
    }
    // a dress of any of the kinds, on one of its bodies
    void any_dress(int which, int at_random) {
        const std::string word = dress_words()[static_cast<std::size_t>(which)];
        // (a liquid or a plant in a body that can hold it)
        std::vector<std::size_t> bodies_;
        for (const std::size_t i : bodies())
            if ((word != "liquid" && word != "plant") || ((hollow_able(parts[i].line) || parts[i].line.kind == "basin") && !filled(parts[i]))) bodies_.push_back(i);
        if (bodies_.empty()) return;
        const std::size_t at = bodies_[static_cast<std::size_t>(at_random) % bodies_.size()];
        Part& p = parts[at];
        for (const ThingLine& l : p.dress)
            if (l.word == word || l.word == "liquid" || l.word == "plant" || l.word == "holds") return;
        const double where = between(rng, 0.2, 0.8);
        if (word == "band") own_dress(p, band_line(where));
        else if (word == "studs") {
            ThingLine l = make("studs", "", "", accent(p.line.of));
            l.set("at", where), l.set("every", 0.12);
            own_dress(p, l);
        } else if (word == "frieze") own_dress(p, frieze_line(p.line.of));
        else if (word == "pattern") own_dress(p, pattern_line(p.line.of));
        else if (word == "panel") {
            std::string pk = pick(rng, or_else(c.panels, {{"panel", 1}, {"hatch", 1}}));
            if (pk == "none") pk = "panel";
            ThingLine l = make("panel", pk);
            l.set("cell", 0.25);
            own_dress(p, l);
        } else if (word == "glow") {
            ThingLine g = glow_line("band");
            g.set("at", where), g.set("tall", 0.06);
            own_dress(p, g);
        } else if (word == "lugs") {
            const std::string lof = accent("");
            const std::string lk = pick(rng, or_else(c.lugs, {{"lug", 1}, {"handle", 1}, {"ring", 1}}));
            ThingLine l = make("lugs", lk, "both", lof);
            l.set("at", std::max(0.45, where)), l.set("size", 0.12);
            if (l.kind != "none") own_dress(p, l);
        } else if (word == "mark") own_dress(p, mark_line(p.line.of));
        else if (word == "liquid") fill(at);
        else if (word == "plant") {
            if (hollow_able(p.line) || p.line.kind == "basin") {
                if (hollow_able(p.line) && p.line.number("hollow") <= 0) p.line.set("hollow", 0.8);
                own_dress(p, plant_line());
            }
        } else if (word == "gauge") {
            ThingLine g = make("gauge", "", "", accent(p.line.of));
            g.set("at", where), g.set("size", 0.14);
            own_dress(p, g);
        } else if (word == "screen") {
            ThingLine sc = make("screen", pick(rng, {{"text", 1}, {"trace", 1}, {"grid", 1}}), "", glow_);
            sc.set("at", where);
            own_dress(p, sc);
        } else if (word == "keys") {
            ThingLine k = make("keys", "", "", glow_);
            k.set("rows", 2), k.set("at", where);
            own_dress(p, k);
        } else if (word == "bank") {
            ThingLine b = make("bank", "", "", glow_);
            b.set("rows", 6), b.set("rule", c.rule), b.set("at", where);
            own_dress(p, b);
        } else if (word == "ladder") {
            own_dress(p, make("ladder", "", "", accent(p.line.of)));
        } else if (word == "rail") {
            ThingLine rl = make("rail", "", "", accent(p.line.of));
            rl.set("tall", 0.15), rl.set("posts", 8);
            own_dress(p, rl);
        }
    }
    // the thing in a group of its like, if it is one stack: smaller, so that they stand on its ground
    void regroup() {
        if (members > 1 || has_arm) return;
        for (const Part& p : parts)
            if (!p.pre.empty() || !p.post.empty()) return;
        const int drawn = 2 + rng.below(std::max(1, c.groups_hi - 1));
        const std::string lay = pick_any(c.layouts, layout_kinds());
        const int count = std::clamp(drawn, 2, 12);
        double widest = 0.05;
        for (const Part& p : parts) widest = std::max(widest, std::max(p.line.number("wide"), p.line.kind == "taper" ? p.line.number("top") : 0.0));
        const double across = 0.94 * r.w;
        const double room = lay == "row" ? across / count : lay == "grid" ? across / std::max(1.0, std::ceil(std::sqrt(static_cast<double>(count)))) : 0.34 * r.w;
        const double by = std::min(1.0, room / widest);
        for (Part& p : parts)
            for (const char* key : {"wide", "top", "deep", "spread"})
                if (p.line.has(key)) p.line.set(key, round2(std::max(0.03, p.line.number(key) * by)));
        members = count, layout = lay, wmax = room, wide = std::min(wide, room);
    }
    // a shelter over the thing, a stack of its own about it: an awning on four poles, or a frame
    void shelter_over(int how) {
        double extent = 0, tall = 0, x = 0, height = 0;
        for (const Part& p : parts) {
            for (const ThingLine& l : p.pre)
                if (l.word == "stack") x = l.number("at"), height = 0;
            const double w = std::max(p.line.number("wide"), p.line.kind == "taper" ? p.line.number("top") : 0.0);
            extent = std::max(extent, std::fabs(x) + w / 2);
            height += height_of(p.line) + p.line.number("floats");
            tall = std::max(tall, height);
        }
        const double w = round2(2 * extent + 0.24);
        if (w > wmax || tall + 0.2 > 4.6) return;
        const bool awning = how < 2;
        ThingLine l = body(awning ? "awning" : "frame", w, tall + 0.2, awning && rng.chance(0.5) ? "cloth" : material());
        l.set("wide", w), l.set("tall", round2(tall + (awning ? 0.15 : 0.2)));
        if (awning) l.set("deep", round2(std::min(deep_max, w)));
        if (!awning) l.set("thick", 0.05);
        // (the thing stands in the middle of the stack at hand: the shelter about it, a stack of its own)
        if (parts.front().pre.empty()) {
            ThingLine s0 = make("stack", "");
            s0.set("at", 0);
            parts.front().pre.push_back(s0);
            parts.front().fresh = true;
        }
        stack_at(0, 0);
        push_stack(l, false);
        stiff = true;
    }

    // ---- dress of every other kind, now and then on any thing: a liquid, a gauge, a screen, keys, a bank of lights, a
    // ladder, a rail, a plant; the more often the more ornate the craft dresses
    void dress_more() {
        const std::vector<std::size_t> bodies_ = bodies();
        if (bodies_.empty()) return;
        const double often = 0.04 + 0.25 * (c.pattern + c.studs + c.relief + c.faces) / 4;
        const int which = rng.below(8), at_random = rng.below(64);
        const bool wanted = rng.chance(often), potted = rng.chance(c.potted);
        Part& p = parts[bodies_[static_cast<std::size_t>(at_random) % bodies_.size()]];
        const double at = between(rng, 0.2, 0.8);
        if (potted && (hollow_able(p.line) || p.line.kind == "basin")) {
            if (!filled(p)) {
                if (hollow_able(p.line) && p.line.number("hollow") <= 0) p.line.set("hollow", 0.8);
                own_dress(p, plant_line());
            }
        }
        if (!wanted || filled(p)) return;
        for (const ThingLine& l : p.dress)
            if (l.word == "screen" || l.word == "bank") return;
        switch (which) {
            case 0:
                if (hollow_able(p.line) || p.line.kind == "basin") fill(static_cast<std::size_t>(&p - parts.data()));
                break;
            case 1: {
                ThingLine g = make("gauge", "", "", rng.chance(0.5) ? "brass" : material());
                const double size = between(rng, 0.08, 0.24);
                g.set("at", at), g.set("size", size);
                own_dress(p, g);
                break;
            }
            case 2: {
                const int kind_of = rng.below(3);
                ThingLine sc = make("screen", kind_of == 0 ? "text" : kind_of == 1 ? "trace" : "grid", "", glow_);
                sc.set("at", at);
                own_dress(p, sc);
                break;
            }
            case 3: {
                ThingLine k = make("keys", "", "", glow_);
                const double rows = 1 + rng.below(4);
                k.set("rows", rows), k.set("at", at);
                own_dress(p, k);
                break;
            }
            case 4: {
                ThingLine b = make("bank", "", "", glow_);
                const double rows = 2 + rng.below(12), rule = rng.below(256);
                b.set("rows", rows), b.set("rule", rule), b.set("at", at);
                own_dress(p, b);
                break;
            }
            case 5:
                own_dress(p, make("ladder", "", "", rng.chance(0.5) ? "iron" : material()));
                break;
            case 6: {
                ThingLine rl = make("rail", "", "", rng.chance(0.5) ? "iron" : material());
                const double tall = between(rng, 0.08, 0.3), posts = 3 + rng.below(13);
                rl.set("tall", tall), rl.set("posts", posts);
                own_dress(p, rl);
                break;
            }
            default:
                if (hollow_able(p.line) || p.line.kind == "basin") {
                    if (hollow_able(p.line) && p.line.number("hollow") <= 0) p.line.set("hollow", 0.8);
                    own_dress(p, plant_line());
                }
                break;
        }
    }

    // ---- a thing that is no light glows as well, if the craft lights its things: a slot, a band or a pane of its light
    // on a body, the whole of a body, or a fire on its top
    void glow_others() {
        if (role_ == 1 || c.lit <= 0 || parts.empty()) return;
        const bool lit = rng.chance(c.lit);
        const int which = rng.below(5), at_random = rng.below(64);
        const double where = between(rng, 0.3, 0.8);
        std::vector<std::size_t> bodies_;
        for (std::size_t i = 0; i < parts.size(); ++i)
            if (parts[i].body && !stands_on_feet(parts[i].line) && parts[i].line.kind != "ring" && parts[i].line.kind != "flame" && parts[i].line.kind != "spark") bodies_.push_back(i);
        if (!lit || bodies_.empty()) return;
        static const char* const kKinds[5] = {"slot", "band", "pane", "whole", "fire"};
        Part& p = parts[which == 4 ? bodies_.back() : bodies_[static_cast<std::size_t>(at_random) % bodies_.size()]];
        // (a fire where nothing else is in its mouth, and nothing stands or floats on it)
        if (which == 4 && (filled(p) || &p != &parts.back())) return;
        ThingLine g = glow_line(kKinds[which]);
        const double tall = height_of(p.line);
        if (which < 3) g.set("at", where);
        if (which == 0) g.set("tall", round2(std::max(0.06, tall * 0.5)));
        if (which == 1) g.set("tall", round2(std::clamp(tall * 0.1, 0.04, 0.12)));
        if (which == 2) g.set("tall", round2(std::max(0.06, tall * 0.4))), g.set("wide", round2(std::max(0.06, p.line.number("wide") * 0.5)));
        if (which == 4 && wants_open(p.line) && p.line.number("hollow") <= 0) p.line.set("hollow", 0.8);
        own_dress(p, g);
    }

    // ---- an arm on a thing that has none, and a part or two of the craft's that hang from it
    void extras() {
        if (has_arm || arm == "none") return;
        const bool wants = rng.chance(role_ == 0 || role_ == 3 ? 0.3 : 0.5);
        std::size_t at = parts.size();
        double best = 0.55;
        for (std::size_t i = 0; i < parts.size(); ++i)
            if (parts[i].body && height_of(parts[i].line) >= 0.3 && top_of(i) > best && !parts[i].line.has("floats")) best = top_of(i), at = i;
        if (!wants || at == parts.size()) return;
        const double room = top_of(at);
        const int count = 1 + rng.below(2);
        std::vector<ThingLine> hung;
        double widest = 0.1;
        for (int i = 0; i < count; ++i) {
            const double w = between(rng, 0.16, 0.36), t = between(rng, 0.16, 0.45);
            const std::string kd = kind(kAny);
            const std::string of = material();
            ThingLine l = body(kd == "frame" || kd == "legs" || kd == "awning" ? "ring" : kd, members > 1 ? std::min(w, 0.2) : w, std::clamp(std::min(t, room * 0.6 / count), 0.06, 3.0), of);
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

    // ---- more stacks on its base, a fork, a join: if the craft makes things of several stacks, things that branch, or
    // joins its stacks
    void more_stacks() {
        if (parts.empty()) return;
        bool many = false;
        for (const Part& p : parts) many = many || !p.pre.empty();
        // a fork: the parts above a part stand twice or three times on it
        const std::string fk = pick(rng, or_else(c.forks, {{"none", 1}}));
        const bool forks = fk != "none" && rng.chance(0.5);
        if (forks && !stiff && members == 1 && parts.size() >= 2) {
            // (on a part that carries what stands on it: the first that is wide)
            for (std::size_t i = 0; i + 1 < parts.size(); ++i) {
                const Part& p = parts[i];
                bool forked = false;
                for (const Part& q : parts) forked = forked || !q.post.empty();
                bool limbs = false;
                for (const ThingLine& d : p.dress) limbs = limbs || limb_line(d);
                if (forked || limbs || !p.pre.empty() || parts[i + 1].fresh || !carries_feet(p.line, 0.1) || p.line.kind == "frame") continue;
                ThingLine f = make("fork", fk);
                const double count = 2 + rng.below(2), spread = top_width(p.line) * rng.range(0.4, 0.9), fallw = between(rng, 0.0, 0.5);
                f.set("count", count), f.set("spread", round2(std::max(0.05, spread))), f.set("fall", fallw);
                // (what stands on the fork stands narrower)
                for (std::size_t j = i + 1; j < parts.size(); ++j) {
                    ThingLine& l = parts[j].line;
                    if (l.has("wide")) l.set("wide", round2(std::max(0.04, l.number("wide") / count)));
                    if (l.has("top")) l.set("top", round2(l.number("top") / count));
                }
                parts[i].post.push_back(f);
                parts[i + 1].fresh = true;
                many = true;
                break;
            }
        }
        // another stack beside it: a smaller one of the craft's kinds, on the same ground
        const bool another = rng.chance(c.stacks);
        const double side = rng.chance(0.5) ? 1 : -1, back = between(rng, -0.4, 0.4);
        if (another && !many && members == 1) {
            const double x = side * std::clamp(wide * 0.5 + 0.15, 0.2, 0.45 * r.w);
            // (the stack at hand moves over to make room)
            ThingLine s0 = make("stack", "");
            s0.set("at", round2(-x * 0.5));
            parts.front().pre.insert(parts.front().pre.begin(), s0);
            parts.front().fresh = true;
            stack_at(round2(x * 0.6), back);
            const std::string kd = kind(kAny);
            const std::string bof = material();
            const double bh = high * rng.range(0.3, 0.7);
            ThingLine b = body(kd == "frame" || kd == "awning" ? "drum" : kd, std::clamp(wide * 0.45, 0.08, wmax * 0.4), bh, bof);
            push_stack(b);
            many = true;
        }
        // a join between its stacks, its members or its branches
        const std::string craft_join = pick(rng, or_else(c.joins, {{"none", 1}}));
        const bool any_join = rng.chance(0.08);
        const int which_join = rng.below(static_cast<int>(join_kinds().size()));
        const std::string jk = craft_join == "none" && any_join ? std::string(join_kinds()[static_cast<std::size_t>(which_join)]) : craft_join;
        bool forked = false;
        for (const Part& p : parts)
            for (const ThingLine& l : p.post) forked = forked || l.word == "fork";
        bool joined = false;
        for (const Part& p : parts)
            for (const ThingLine& l : p.post) joined = joined || l.word == "join";
        bool holds = false;  // (a join stands on the part before it: never on one that holds a part)
        for (const ThingLine& d : parts.back().dress) holds = holds || d.word == "holds";
        const bool joins = jk != "none" && (rng.chance(0.6) || craft_join == "none") && (many || members > 1) && !joined && !forked && !holds;
        if (joins) {
            ThingLine j = make("join", jk, "", rng.chance(0.5) ? main_of : material());
            const double at = between(rng, 0.5, 1.0), sag = between(rng, 0.0, 0.6), thick = between(rng, 0.02, 0.1), flags = rng.chance(0.3) ? 2 + rng.below(8) : 0, tall = between(rng, 0.1, 0.5);
            j.set("at", at), j.set("sag", sag), j.set("thick", thick), j.set("flags", flags), j.set("tall", tall);
            parts.back().post.push_back(j);
            stiff = true;
        }
    }

    // ---- what moves: a thing that moves, if the craft's things move
    void motion() {
        if (parts.empty()) return;
        const std::string how = pick(rng, or_else(c.motions, {{"none", 1}}));
        const bool moves = rng.chance(c.moving);
        const int at_random = rng.below(64);
        if (!moves || how == "none") return;
        // on the part it suits: what turns a round part or a wheel, what bobs a part that floats, what swings what hangs, what
        // flickers or pulses a light, what pours or drips or smokes or steams or throws arcs the top
        std::size_t at = parts.size() - 1;
        std::vector<std::size_t> fits;
        for (std::size_t i = 0; i < parts.size(); ++i) {
            const ThingLine& l = parts[i].line;
            bool glowing = false;
            for (const ThingLine& d : parts[i].dress) glowing = glowing || d.word == "glow";
            if ((how == "turn" && (l.kind == "wheel" || round_part(l))) || (how == "bob" && i > 0 && !parts[i].fresh) || ((how == "flicker" || how == "pulse") && glowing) ||
                (how == "wave" && (l.of == "cloth" || l.kind == "banner" || l.kind == "sail")))
                fits.push_back(i);
        }
        if (!fits.empty()) at = fits[static_cast<std::size_t>(at_random) % fits.size()];
        Part& p = parts[at];
        if (how == "swing") {
            // what hangs from its arms swings; if nothing hangs, an arm from its tallest part, and what hangs from it
            for (Part& q : parts)
                for (std::size_t d = 0; d < q.dress.size(); ++d)
                    if (q.dress[d].word == "hangs") {
                        q.dress.insert(q.dress.begin() + static_cast<std::ptrdiff_t>(d) + 1, moves_line("swing"));
                        return;
                    }
            std::size_t tallest = 0;
            for (std::size_t i = 0; i < parts.size(); ++i)
                if (parts[i].body && top_of(i) > top_of(tallest)) tallest = i;
            const std::string kd0 = kind(kHead);
            const std::string kd = kd0 == "frame" || kd0 == "legs" || kd0 == "awning" || kd0 == "net" || kd0 == "desk" ? "orb" : kd0;
            const double hw = between(rng, 0.08, 0.2), ht = between(rng, 0.1, 0.25);
            const std::string of = material();
            ThingLine h = body(kd, hw, std::min(ht, std::max(0.06, top_of(tallest) * 0.4)), of);
            const ThingLine swing = moves_line("swing");
            const std::string way = side_of(false);
            arm_on(tallest, "straight", way, std::max(0.2, h.number("wide") / 2 + 0.1), {h, swing});
            has_arm = true;
            return;
        }
        if ((how == "flicker" || how == "pulse") && std::find(fits.begin(), fits.end(), at) == fits.end()) own_dress(p, glow_line("band"));
        if (how == "bob" && at > 0 && !p.fresh && p.line.number("floats") <= 0 && !stands_on_feet(p.line)) {
            const double gap = between(rng, 0.06, 0.2);
            p.line.set("floats", gap);
        }
        if (how == "pour" || how == "drip") {
            if (hollow_able(p.line) && p.line.number("hollow") <= 0) p.line.set("hollow", 0.7);
        }
        own_dress(p, moves_line(how));
    }

    // ---- off the axis: a lean, steps aside, parts that float; either way, on both axes of the ground
    void off_axis() {
        if (stiff) return;
        for (std::size_t i = 1; i < parts.size(); ++i) {
            ThingLine& l = parts[i].line;
            const ThingLine& under = parts[i - 1].line;
            const double part = rng.range(0.3, 0.95), way = rng.chance(0.5) ? 1.0 : -1.0;
            const bool steps = c.aside > 0 && rng.chance(c.aside);
            const bool back = rng.chance(0.35);
            const double gap = between(rng, 0.06, 0.4);
            const bool floats = c.floats > 0 && rng.chance(c.floats);
            if (parts[i].fresh || !parts[i].post.empty() || !parts[i - 1].post.empty()) continue;
            // as far as it still stands on what is below it, with a hand's breadth to spare
            const double room = (top_width(under) + foot_span(l)) / 2 - 0.14;
            if (steps && room > 0.02 && !stands_on_feet(l) && carries_feet(under, 0.05)) l.set(back ? "toward" : "aside", round2(way * room * part * (back ? 0.6 : 1.0)));
            if (floats) l.set("floats", gap);
        }
        if (c.lean > 0) {
            // as far as each part still stands on the one below it
            double most = 0.6;
            for (std::size_t i = 1; i < parts.size(); ++i) {
                if (parts[i].fresh) continue;
                const ThingLine& under = parts[i - 1].line;
                if (parts[i].line.number("floats") > 0) continue;
                const double room = (top_width(under) + foot_span(parts[i].line)) / 2 - 0.14 - std::fabs(parts[i].line.number("aside")) - std::fabs(parts[i].line.number("toward"));
                most = std::min(most, std::max(0.0, room) / std::max(0.05, height_of(under)));
            }
            const double lean = rng.range(0.3, 1.0), way = rng.chance(0.5) ? 1.0 : -1.0, across = rng.range(-1.0, 1.0);
            const bool leans = rng.chance(0.6);
            if (leans && most >= 0.02) {
                const double amount = std::min(std::min(c.lean, 0.6) * lean, most);
                r.lean = round2(way * amount);
                r.lean_y = round2(amount * across * 0.7);
            }
        }
    }

    // ---- what stands on feet finds them room: a slab under it, if what is below does not carry them
    void stand_feet() {
        for (std::size_t i = 1; i < parts.size(); ++i) {
            const ThingLine l = parts[i].line;
            if (!stands_on_feet(l) || l.number("floats") > 0 || parts[i].fresh) continue;
            const double span = l.kind == "awning" ? std::max(l.number("wide"), l.number("deep")) : l.number("wide");
            if (carries_feet(parts[i - 1].line, span) && (l.kind != "awning" || l.number("deep") <= 0 || parts[i - 1].line.number("deep") <= 0 ||
                                                         parts[i - 1].line.number("deep") + 0.02 >= l.number("deep")))
                continue;
            ThingLine slab = make("part", "slab", "square", solid_of(parts[i - 1].line));
            slab.set("wide", std::min(2.95, round2(l.number("wide") + 0.02))), slab.set("tall", 0.05);
            if (l.kind == "awning") slab.set("deep", std::min(deep_max, round2(std::max(l.number("deep"), l.number("wide")) + 0.02)));
            // (it takes over what came before the part: the fork it stands on)
            Part s{slab, {}, {}, {}, false, false};
            parts.insert(parts.begin() + static_cast<std::ptrdiff_t>(i), s);
            ++i;
        }
    }

    // ---- written out: the group, then each part with its dress; and its note, in words
    void write() {
        // (no taller than a map can place, stack by stack)
        double tall = 0, tallest = 0;
        for (const Part& p : parts) {
            if (!p.pre.empty()) tallest = std::max(tallest, tall), tall = 0;
            tall += height_of(p.line) + p.line.number("floats");
        }
        tallest = std::max(tallest, tall);
        if (tallest > 4.8)
            for (Part& p : parts) {
                p.line.set("tall", round2(std::max(0.04, p.line.number("tall") * 4.8 / tallest)));
                if (p.line.kind == "ring" || p.line.kind == "orb" || p.line.kind == "spark" || (p.line.kind == "wheel" && p.line.number("flat") == 0))
                    p.line.set("wide", round2(std::max(0.12, p.line.number("wide") * 4.8 / tallest)));
                if (p.line.kind == "desk") p.line.set("back", round2(std::max(0.04, p.line.number("back") * 4.8 / tallest)));
            }
        if (members > 1) {
            ThingLine g = make("group", layout);
            double widest = 0.05;
            for (const Part& p : parts) widest = std::max(widest, std::max(p.line.number("wide"), p.line.kind == "taper" ? p.line.number("top") : 0.0));
            const double apart = rng.range(1.0, 1.2), ring = rng.range(0.2, 0.42), fallw = between(rng, 0.0, 0.45), turn = between(rng, 0.0, 1.0), rule = rng.below(256), start = 1 + rng.below(255);
            const double across = 0.96 * r.w, room = 0.48 * std::min(r.w * 1.0, r.h * 2.0);
            double spread = layout == "row" ? std::min(widest * apart, (across - widest) / (members - 1)) : std::min(ring * std::max(1, r.w), room - widest / 2);
            if (layout == "grid" || layout == "cells") {
                const double cols = std::ceil(std::sqrt(static_cast<double>(members))) + (layout == "cells" ? 1 : 0);
                spread = std::min(widest * apart, (across - widest) / std::max(1.0, cols));
            }
            g.set("count", members), g.set("spread", round2(std::max(0.03, spread))), g.set("fall", fallw);
            if (layout == "spiral" || layout == "ring" || layout == "cluster") g.set("turn", turn);
            if (layout == "cells") g.set("rule", rule), g.set("start", start);
            r.lines.push_back(g);
        }
        std::string words;
        int told = 0;
        const int all = static_cast<int>(parts.size());
        for (const Part& p : parts) {
            for (const ThingLine& l : p.pre) r.lines.push_back(l);
            r.lines.push_back(p.line);
            // its own dress; what it holds (each with its dress); a join that stands on it (and what hangs from the join);
            // then what it holds out (each arm with its tip, its branches and what hangs from them). (A part never both
            // holds a part and carries a join or a fork.)
            std::size_t limbs = 0;
            while (limbs < p.dress.size() && !limb_line(p.dress[limbs])) ++limbs;
            for (std::size_t d = 0; d < limbs; ++d) r.lines.push_back(p.dress[d]);
            std::vector<ThingLine> held, out;
            bool holding = false;
            for (std::size_t d = limbs; d < p.dress.size(); ++d) {
                const ThingLine& l = p.dress[d];
                if (l.word == "holds") holding = true;
                else if (l.word == "arm") holding = false;
                (holding ? held : out).push_back(l);
            }
            for (const ThingLine& d : held) r.lines.push_back(d);
            for (const ThingLine& d : p.post) r.lines.push_back(d);
            for (const ThingLine& d : out) r.lines.push_back(d);
            if (told < 5) words += (told == 0 ? "" : told + 1 == std::min(all, 5) ? " and " : ", ") + article(part_word(p.line));
            ++told;
        }
        for (ThingLine& l : r.lines)
            for (auto& kv : l.numbers) kv.second = round2(kv.second);
        // (no taller than a map can place, with what it holds out and what stands on top of what)
        for (int round = 0; round < 8 && thing_height(r) > 4.95; ++round)
            for (ThingLine& l : r.lines) {
                if (l.word == "part" || l.word == "hangs" || l.word == "holds") {
                    if (l.has("tall")) l.set("tall", round2(std::max(0.04, l.number("tall") * 0.92)));
                    if (l.has("floats")) l.set("floats", round2(l.number("floats") * 0.92));
                    if (l.kind == "ring" || l.kind == "orb" || l.kind == "spark" || (l.kind == "wheel" && l.number("flat") == 0)) l.set("wide", round2(std::max(0.1, l.number("wide") * 0.92)));
                }
                if (l.word == "arm" || l.word == "branch") l.set("rise", round2(l.number("rise") * 0.9));
            }
        std::string note = said.empty() ? "" : said + ": ";
        if (members > 1 && said.find(" in a ") == std::string::npos) note += std::to_string(members) + " in a " + layout + ", each ";
        note += words + (all > 5 ? " and more" : "") + (all > 1 ? ", from the foot up" : "") + "; of " + main_of;
        int lights = 0, hung = 0, stacks = 1;
        std::string extra;
        for (const ThingLine& l : r.lines) {
            if (l.word == "glow") ++lights;
            if (l.word == "stack" && &l != &r.lines.front()) ++stacks;
            if (l.word == "hangs") ++hung, extra += std::string(hung == 1 ? "; from it hangs " : " and ") + article(part_word(l));
            if (l.word == "arm") extra += "; " + article(l.kind == "straight" ? "straight arm" : l.kind) + (l.form == "both" ? " to both sides" : "");
            if (l.word == "branch") extra += ", that branches";
            if (l.word == "tip") extra += ", ending in " + article(l.kind);
            if (l.word == "mark") extra += "; " + article(l.kind) + " for a mark";
            if (l.word == "frieze") extra += "; a frieze of rule " + std::to_string(static_cast<int>(l.number("rule")));
            if (l.word == "fork") extra += "; it forks in " + std::to_string(static_cast<int>(l.number("count")));
            if (l.word == "join") extra += "; " + article(l.kind) + " joins its stacks";
            if (l.word == "moves") extra += "; it " + std::string(l.kind == "turn" ? "turns" : l.kind == "bob" ? "bobs" : l.kind == "swing" ? "swings" : l.kind == "flicker" ? "flickers" : l.kind == "pulse" ? "pulses" : l.kind == "drip" ? "drips" : l.kind == "pour" ? "pours" : l.kind == "smoke" ? "smokes" : l.kind == "steam" ? "steams" : l.kind == "wave" ? "waves" : "throws arcs");
            if (l.word == "plant") extra += "; " + l.of + " grows in it";
        }
        note += extra;
        if (stacks > 1) note += "; " + std::to_string(stacks) + " stacks on one base";
        if (lights > 0) note += "; " + std::string(lights * members == 1 ? "one light" : std::to_string(lights * members) + " lights");
        if (r.lean != 0 || r.lean_y != 0) note += "; it leans";
        r.note = note;
    }
};

ObjectRecord make_thing(const CraftRecord& c, int role, int k, uint64_t seed, int attempt) { return Maker(c, role, k, seed, attempt).thing(); }

// ------------------------------------------------------------ repairing --

// Mends a thing where a hard limit says so: lower (for the reach and the shadow), narrower (for the ground), nearer its
// axis (for a part that touches nothing; and, if that does not help, a slab under the part for it to stand on); a plant
// that reaches too far gives way to a smaller one of the craft's.
void repair(ObjectRecord& r, const std::vector<ThingFault>& faults, int round, const CraftRecord& c) {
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
            if (l.word == "part" || l.word == "hangs" || l.word == "holds") scale(l, "tall", 0.85, 0.03), scale(l, "floats", 0.85, 0.02), scale(l, "back", 0.85, 0.04);
            if ((l.word == "part" || l.word == "hangs") && (l.kind == "ring" || l.kind == "orb" || l.kind == "wheel" || l.kind == "spark")) scale(l, "wide", 0.85, 0.06);
            if (l.word == "arm" || l.word == "branch") scale(l, "rise", 0.85, 0.02), scale(l, "long", 0.85, 0.06), scale(l, "drop", 0.85, 0.0);
            if (l.word == "group" || l.word == "fork") scale(l, "spread", 0.85, 0.02);
            if (l.word == "stack") scale(l, "at", 0.8, 0.0), scale(l, "back", 0.8, 0.0);
            if (l.word == "plant" && round >= 1 && !c.plants.empty()) {
                // (the smallest of the craft's plants: the one generated from the smallest seed, or the first named)
                l.of = c.plants.front().first;
                if (round >= 3) l.word = "liquid", l.kind = "still", l.of = "water", l.numbers.clear();
            }
        }
        if (narrower) {
            if (l.word == "part") scale(l, "wide", 0.85, 0.03), scale(l, "deep", 0.85, 0.03), scale(l, "top", 0.85, 0.0), scale(l, "aside", 0.5, 0.0), scale(l, "toward", 0.5, 0.0);
            if (l.word == "part" && l.kind == "bone" && l.form == "lying") scale(l, "tall", 0.85, 0.1);  // (its length lies along the ground)
            if (l.word == "group" || l.word == "fork") scale(l, "spread", 0.85, 0.02);
            if (l.word == "stack") scale(l, "at", 0.8, 0.0), scale(l, "back", 0.8, 0.0);
        }
        if (nearer && l.word == "part" && (l.has("aside") || l.has("toward"))) {
            if (l.has("aside")) l.set("aside", std::round(l.number("aside") * 50) / 100);
            if (l.has("toward")) l.set("toward", std::round(l.number("toward") * 50) / 100);
            moved = true;
        }
        if (nearer && l.word == "fork") scale(l, "spread", 0.7, 0.0), moved = true;
    }
    if (nearer && (r.lean != 0 || r.lean_y != 0)) r.lean = std::round(r.lean * 50) / 100, r.lean_y = std::round(r.lean_y * 50) / 100, moved = true;
    if (narrower) r.lean = std::round(r.lean * 70) / 100, r.lean_y = std::round(r.lean_y * 70) / 100;
    if (nearer && (!moved || round >= 2) && loose > 0 && loose < static_cast<int>(r.lines.size())) {
        const ThingLine& part = r.lines[static_cast<std::size_t>(loose)];
        ThingLine slab = make("part", "slab", "square", part.of.empty() || !find_thing_line("part", "slab") ? "stone" : part.of);
        if (part.word == "part" && (part.kind == "flame" || part.kind == "spark")) slab.of = "stone";
        slab.set("wide", std::min(2.95, round2(std::max(0.1, part.number("wide")) + 0.04))), slab.set("tall", 0.05);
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
        r.lean = 0, r.lean_y = 0;
        // (a join, a fork or a stack left with nothing after it goes too)
        while (!r.lines.empty() && (r.lines.back().word == "join" || r.lines.back().word == "fork" || r.lines.back().word == "stack")) r.lines.pop_back();
        bool joins = false;
        for (const ThingLine& l : r.lines) joins = joins || l.word == "join";
        if (joins) continue;
        std::string why;
        Records rs;
        if (thing_faults(r).empty()) return r;
    }
    ThingLine block = make("part", "block", "", "stone");
    for (const ThingLine& l : r.lines)
        if (l.word == "part" && !l.of.empty() && l.kind != "flame" && l.kind != "spark") {
            block.of = l.of;
            break;
        }
    block.set("wide", 0.4), block.set("tall", 0.4);
    r.lines = {block};
    r.lean = 0, r.lean_y = 0;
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
        for (int k = 0; k < catalogue_count(c, role); ++k) {
            ObjectRecord thing;
            bool holds = false;
            for (int attempt = 0; attempt < 6 && !holds; ++attempt) {
                thing = make_thing(c, role, k, seed, attempt);
                std::vector<ThingFault> faults = thing_faults(thing);
                const std::string why = faults.empty() ? "" : thing.name + ": " + faults[0].why;
                for (int round = 0; round < 8 && !faults.empty(); ++round) {
                    repair(thing, faults, round, c);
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

// One of n options, by the leanings' weights of them: as rng.below(n) draws it where they are all alike (no
// leanings), else by their weights; either way one draw.
int lean_index(FeatureRng& rng, const std::vector<double>& w) {
    bool alike = true;
    for (const double v : w) alike = alike && v == w.front();
    if (alike) return rng.below(static_cast<int>(w.size()));
    double sum = 0;
    for (const double v : w) sum += v;
    const double at = rng.uniform() * sum;
    double run = 0;
    for (std::size_t i = 0; i < w.size(); ++i) {
        run += w[i];
        if (at < run) return static_cast<int>(i);
    }
    return static_cast<int>(w.size()) - 1;
}

// Weights on a few of the names: `most` of them at the most, each heavy or light; which names, and how heavy, lean
// toward the leanings.
Weights few(FeatureRng& rng, const Lean& lean, const char* choice, const std::vector<const char*>& names, int least, int most) {
    const int n = static_cast<int>(names.size()), want = std::min(n, least + rng.below(most - least + 1));
    std::vector<int> left;
    for (int i = 0; i < n; ++i) left.push_back(i);
    std::vector<std::pair<int, double>> taken;
    for (int i = 0; i < want; ++i) {
        std::vector<double> w;
        for (const int k : left) w.push_back(lean.scaled(choice, names[static_cast<std::size_t>(k)], 1.0));
        const int at = lean_index(rng, w);
        const double heavy = rng.range(1.0, 5.0);
        const int name = left[static_cast<std::size_t>(at)];
        const double raw = i == 0 ? heavy + 2 : heavy;
        const double weight = lean.on() ? std::max(0.01, round2(lean.scaled(choice, names[static_cast<std::size_t>(name)], raw))) : std::round(raw * 2) / 2;
        taken.push_back({name, weight});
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
        {"gate", "gates"}, {"steps", "steps"}, {"plinth", "plinths"}, {"trestle", "trestles"}, {"crate", "crates"}, {"barrel", "barrels"}, {"goods", "goods"}, {"basin", "basins"},
        {"chest", "chests"}, {"amphora", "amphorae"}, {"cauldron", "cauldrons"}, {"rack", "racks"}, {"pot", "pots with plants"}, {"nest", "nests"}, {"shelf", "shelves"},
        {"made", "the hand-made kinds"}, {"orb", "orbs"}, {"crystal", "crystals"}, {"candles", "candles"}, {"chandelier", "chandeliers"}, {"torch", "torches"},
        {"string", "strings of lights"}, {"lamp", "lamps"}, {"beacon", "beacons"}, {"flags", "flags"}, {"mask", "masks"}, {"wheel", "wheels"}, {"signpost", "signposts"},
        {"bones", "bones"}, {"shrine", "shrines"}, {"horns", "horns"}, {"sign", "signs"}, {"urn", "great urns"}, {"fountain", "fountains"}, {"kiln", "kilns"},
        {"boulder", "boulders with doors"}, {"colossus", "colossi"}, {"arch", "arches"}, {"orrery", "orreries"}, {"tree", "trees of forks"}, {"grammar", "machines"},
        {"engine", "engines"}, {"mill", "mills"}, {"press", "presses"}, {"pump", "pumps"}, {"crane", "cranes"}, {"loom", "looms"}, {"drill", "drills"}, {"boiler", "boilers"},
        {"tank", "tanks"}, {"vat", "vats"}, {"still", "stills"}, {"cistern", "cisterns"}, {"kettle", "kettles"}, {"console", "consoles"}, {"antenna", "antennas"},
        {"coil", "coils"}, {"dial", "dials"}, {"lens", "lenses"}, {"cart", "carts"}, {"stall", "stalls"}, {"barrow", "barrows"}, {"wagon", "wagons"}, {"sledge", "sledges"},
        {"litter", "litters"}, {"lying", "drums that lie"}, {"shell", "shells"}, {"coil", "coils"},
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
    s += "; " + two_of(c.machinery) + "; " + two_of(c.vessels) + "; " + two_of(c.instruments) + "; " + two_of(c.carts);
    s += "; rule " + std::to_string(c.rule) + (c.free ? ", not mirrored" : "");
    if (c.groups_hi > 1) s += "; in groups of up to " + std::to_string(c.groups_hi);
    if (c.lamps_hi > 1) s += "; up to " + std::to_string(c.lamps_hi) + " lights";
    if (c.lit >= 0.3) s += "; things that glow";
    if (c.lean > 0) s += "; leaning";
    if (c.aside > 0) s += "; stepped aside";
    if (c.floats > 0) s += "; floating";
    if (c.moving >= 0.5) s += "; much moves";
    if (c.stacks >= 0.5) s += "; of many stacks";
    return s;
}

// A number of the craft over its whole range, its ends included: either end now and then, else anywhere between;
// leaned toward an axis (or against it) as the leanings say.
double over(FeatureRng& rng, const Lean& lean, int axis, bool against = false, double ends = 0.12) {
    const double u = rng.uniform(), side = rng.uniform();
    double v = u < ends ? (side < 0.5 ? 0.0 : 1.0) : (u - ends) / (1 - ends);
    if (axis >= 0) v = lean.place(v, axis, against);
    return round2(std::clamp(v, 0.0, 1.0));
}

}  // namespace

CraftRecord generate_craft(uint64_t seed, const Leanings& leanings) {
    FeatureRng rng(seed, salt("craft"));
    const Lean lean{leanings};
    CraftRecord c;
    c.name = generated_name(seed);
    c.materials = few(rng, lean, "materials", names_of("materials"), 1, 3);
    c.parts = few(rng, lean, "parts", names_of("parts"), 2, 6);
    c.feet = few(rng, lean, "feet", names_of("feet"), 1, 3);
    c.caps = few(rng, lean, "caps", names_of("caps"), 1, 3);
    c.lights = few(rng, lean, "lights", names_of("lights"), 1, 4);
    c.glows = few(rng, lean, "glows", names_of("glows"), 1, 2);
    c.arms = few(rng, lean, "arms", names_of("arms"), 1, 3);
    c.layouts = few(rng, lean, "layouts", names_of("layouts"), 1, 3);
    c.containers = few(rng, lean, "containers", names_of("containers"), 1, 4);
    c.markers = few(rng, lean, "markers", names_of("markers"), 1, 4);
    c.monuments = few(rng, lean, "monuments", names_of("monuments"), 1, 4);
    c.machinery = few(rng, lean, "machinery", names_of("machinery"), 1, 3);
    c.vessels = few(rng, lean, "vessels", names_of("vessels"), 1, 3);
    c.instruments = few(rng, lean, "instruments", names_of("instruments"), 1, 4);
    c.carts = few(rng, lean, "carts", names_of("carts"), 1, 3);
    c.panels = few(rng, lean, "panels", names_of("panels"), 1, 3);
    c.lugs = few(rng, lean, "lugs", names_of("lugs"), 1, 2);
    c.tips = few(rng, lean, "tips", names_of("tips"), 1, 3);
    c.forks = few(rng, lean, "forks", names_of("forks"), 1, 2);
    c.joins = few(rng, lean, "joins", names_of("joins"), 1, 3);
    c.motions = few(rng, lean, "motions", names_of("motions"), 1, 4);
    c.liquids = few(rng, lean, "liquids", names_of("liquids"), 1, 2);
    c.patterns = few(rng, lean, "patterns", names_of("patterns"), 1, 2);
    c.volumes = few(rng, lean, "volumes", names_of("volumes"), 1, 3);
    c.tops = few(rng, lean, "tops", names_of("tops"), 1, 4);
    // the plants of its pots: plants that seeds make, one to three of them
    {
        const int count = 1 + rng.below(3);
        for (int i = 0; i < count; ++i) {
            const uint64_t plant = 1 + mix64(seed * 977 + static_cast<uint64_t>(i)) % 400;
            const double weight = rng.range(1.0, 4.0);
            const std::string name = generated_name(plant);
            bool known = false;
            for (const auto& kv : c.plants) known = known || kv.first == name;
            if (!known) c.plants.push_back({name, std::round(weight * 2) / 2});
        }
    }
    // the curve of what it turns, over all it can be
    c.foot = between(rng, 0.12, 1.0);
    c.belly = between(rng, 0.0, 1.0);
    c.neck = between(rng, 0.08, 1.0);
    c.lip = between(rng, 0.0, 1.0);
    const double waist = between(rng, 0.2, 0.8);
    c.waist = rng.chance(0.3) ? round2(lean.place(waist, kOrnate)) : 0;
    c.shoulder = between(rng, 0.0, 1.0);
    c.slender = over(rng, lean, kTall);
    c.size = over(rng, lean, kHeavy);
    c.stack_lo = 1 + rng.below(4);
    c.stack_hi = std::min(9, c.stack_lo + rng.below(6));
    c.bands_lo = rng.below(4);
    {
        const double more = over(rng, lean, kOrnate);
        c.bands_hi = std::min(6, c.bands_lo + static_cast<int>(std::lround(more * 6)));
    }
    // (one of a thing as a rule; else up to so many, or always so many: the habit of a people)
    const int groups = 2 + rng.below(11), lamps = 2 + rng.below(6);
    c.groups_hi = rng.chance(0.55) ? groups : 1;
    c.groups_lo = rng.chance(0.3) ? c.groups_hi : 1;
    c.lamps_hi = rng.chance(lean.place(0.55, kGlow)) ? lamps : 1;
    c.lamps_lo = rng.chance(0.3) ? c.lamps_hi : 1;
    const double studs = over(rng, lean, kOrnate);
    c.studs = rng.chance(0.6) ? studs : 0;
    c.hollow = over(rng, lean, -1);
    const double pattern = over(rng, lean, kOrnate);
    c.pattern = rng.chance(0.55) ? pattern : 0;
    const double lit = over(rng, lean, kGlow);
    c.lit = rng.chance(0.45) ? lit : 0;
    static const int kRules[14] = {30, 54, 60, 90, 110, 150, 22, 45, 73, 102, 105, 126, 182, 18};
    const int any = rng.below(256);
    c.rule = rng.chance(0.6) ? kRules[rng.below(14)] : any;
    c.free = rng.chance(lean.place(0.4, kOrder, true));
    for (int role = 0; role < kThingRoles; ++role)
        if (rng.chance(lean.place(0.5, kOrnate))) c.frieze_on.push_back(role_name(role));
    const double lean_by = over(rng, lean, kOrder, true), aside = over(rng, lean, kOrder, true), floats = over(rng, lean, kOrder, true);
    c.lean = rng.chance(0.35) ? lean_by : 0;
    c.aside = rng.chance(0.35) ? aside : 0;
    c.floats = rng.chance(0.25) ? floats : 0;
    // its limbs, its surfaces, its habits
    const double branch = over(rng, lean, kOrnate), tipped = over(rng, lean, kOrnate), along = over(rng, lean, kOrnate);
    c.branch = rng.chance(0.5) ? branch : 0;
    c.tipped = rng.chance(0.6) ? tipped : 0;
    c.along = rng.chance(0.5) ? along : 0;
    const double relief = over(rng, lean, kOrnate), faces = over(rng, lean, kOrnate);
    c.relief = rng.chance(0.5) ? relief : 0;
    c.faces = rng.chance(0.5) ? faces : 0;
    const double potted = over(rng, lean, kOrnate), stacks = over(rng, lean, kOrnate), moving = over(rng, lean, kGlow);
    c.potted = rng.chance(0.4) ? potted : 0;
    c.stacks = rng.chance(0.5) ? stacks : 0;
    c.moving = rng.chance(0.75) ? moving : 0;
    // how many things of each role: as many as the roles have as a rule, or fewer or more
    static const int kMost[kThingRoles] = {5, 4, 4, 3, 4, 3, 5, 3};
    for (int role = 0; role < kThingRoles; ++role) {
        const bool other = rng.chance(0.35);
        const int count = rng.below(kMost[role] + 1);
        c.catalogue[role] = other ? count : kCatalogue[role];
    }
    // the grammar of its machines
    c.mirror = over(rng, lean, kOrder);
    c.tall = round2(0.5 + 1.5 * over(rng, lean, kTall));
    c.wide = round2(0.4 + 0.6 * over(rng, lean, kHeavy));
    c.deep = round2(0.4 + 0.6 * over(rng, lean, kHeavy));
    c.sides = over(rng, lean, kOrder);
    c.plinth = over(rng, lean, kHeavy);
    c.mlights = static_cast<int>(std::lround(6 * over(rng, lean, kGlow)));
    c.pipes = static_cast<int>(std::lround(4 * over(rng, lean, kOrnate)));
    c.turns = over(rng, lean, -1);
    const int face_any = rng.below(256);
    c.face_rule = rng.chance(0.5) ? kRules[rng.below(14)] : face_any;
    c.face_free = rng.chance(lean.place(0.35, kOrder, true));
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
    if (role < 0 || role >= kThingRoles || k < 1 || k > catalogue_count(craft, role)) return nullptr;
    const std::vector<ObjectRecord>& all = catalogue(craft, seed);
    int at = k - 1;
    for (int before = 0; before < role; ++before) at += catalogue_count(craft, before);
    return at < static_cast<int>(all.size()) ? &all[static_cast<std::size_t>(at)] : nullptr;
}

ObjectRecord made_thing(const CraftRecord& craft, std::string_view kind, int w, int h) {
    ObjectRecord r;
    const ObjectKind* k = find_object_kind(kind);
    r.name = craft.name + " " + std::string(kind);
    r.w = w > 0 ? w : k ? k->w : 1, r.h = h > 0 ? h : k ? k->h : 1;
    if (w > 0) r.name += " " + std::to_string(r.w) + " by " + std::to_string(r.h);
    const int role = kind_role(kind);
    r.role = role_name(std::max(0, role));
    r.paint = craft.paint, r.trim = craft.trim;
    if (role == 4 || role == 5) r.takes = kind == "machine" ? "both" : "pipe";
    if (role == 6) r.takes = kind == "antenna" ? "" : "conduit";
    const std::string of = craft.materials.empty() ? "boards" : heaviest(craft.materials);
    r.note = "the hand-made " + std::string(kind) + ", made in " + of + ", painted " + r.paint + " and " + r.trim;
    ThingLine l;
    l.word = "made", l.kind = std::string(kind), l.of = of;
    r.lines.push_back(l);
    ThingLine g;
    g.word = "glow", g.kind = "whole", g.of = craft.glows.empty() ? "lamp" : heaviest(craft.glows);
    r.lines.push_back(g);
    return r;
}

const ObjectRecord* kind_thing(const CraftRecord& craft, uint64_t seed, std::string_view kind) {
    if (plain_craft(craft)) return nullptr;
    int k = 1;
    const int role = kind_role(kind, &k);
    if (role < 0) return nullptr;
    const int count = catalogue_count(craft, role);
    if (count > 0) return catalogue_thing(craft, seed, role, (k - 1) % count + 1);
    static std::mutex lock;
    static std::map<std::string, std::unique_ptr<ObjectRecord>> all;
    const std::string key = write_record(craft) + "#" + std::string(kind);
    const std::lock_guard<std::mutex> hold(lock);
    auto& slot = all[key];
    if (!slot) slot = std::make_unique<ObjectRecord>(made_thing(craft, kind));
    return slot.get();
}

Leanings craft_leanings(const CraftRecord& c, uint64_t seed) {
    // on its record: for each axis, the weighted place of the options of each of its choices that have one there, and
    // the place of its numbers; on its catalogue: what its things are made of, how tall, how dressed, how still, how lit
    double sum[6] = {0, 0, 0, 0, 0, 0}, count[6] = {0, 0, 0, 0, 0, 0};
    const auto& all = profiles();
    const auto add = [&](int a, double v) { sum[a] += v, count[a] += 1; };
    const std::pair<const char*, const Weights*> choices[] = {
        {"materials", &c.materials}, {"parts", &c.parts}, {"feet", &c.feet}, {"caps", &c.caps}, {"arms", &c.arms}, {"tips", &c.tips}, {"layouts", &c.layouts},
        {"forks", &c.forks}, {"joins", &c.joins}, {"motions", &c.motions}, {"patterns", &c.patterns}, {"panels", &c.panels}, {"lugs", &c.lugs}, {"volumes", &c.volumes},
        {"tops", &c.tops}, {"containers", &c.containers}, {"lights", &c.lights}, {"markers", &c.markers}, {"monuments", &c.monuments}, {"machinery", &c.machinery},
        {"vessels", &c.vessels}, {"instruments", &c.instruments}, {"carts", &c.carts}, {"liquids", &c.liquids}};
    for (const auto& [choice, w] : choices)
        for (int a = 0; a < 6; ++a) {
            double num = 0, den = 0;
            for (const auto& [name, weight] : *w) {
                const auto found = all.find(std::string(choice) + "/" + name);
                if (found == all.end() || found->second.a[a] < 0) continue;
                num += weight * found->second.a[a], den += weight;
            }
            if (den > 0) add(a, num / den);
        }
    add(kTall, c.slender);
    add(kHeavy, c.size);
    add(kOrnate, (c.bands_hi / 6.0 + c.studs + c.pattern + c.relief + c.faces + c.branch + c.tipped + c.along) / 8);
    add(kOrder, (4 - c.lean - c.aside - c.floats - (c.free ? 1 : 0) + c.mirror) / 5);
    add(kGlow, (c.lit + (c.lamps_hi - 1) / 6.0 + c.mlights / 6.0) / 3);
    // its catalogue
    if (!plain_craft(c)) {
        double round = 0, heavy = 0, parts = 0, tall = 0, ornate = 0, still = 0, lit = 0, things = 0;
        for (const ObjectRecord& r : catalogue(c, seed)) {
            things += 1;
            int dress = 0, kinds = 0;
            bool off = r.lean != 0 || r.lean_y != 0, glowing = false;
            double widest = 0.05;
            for (const ThingLine& l : r.lines) {
                if (l.word == "part" || l.word == "hangs" || l.word == "holds") {
                    const auto found = all.find("parts/" + l.kind);
                    if (found != all.end()) {
                        if (found->second.a[kRound] >= 0) round += found->second.a[kRound], parts += 1;
                        if (found->second.a[kHeavy] >= 0) heavy += found->second.a[kHeavy];
                        else heavy += 0.5;
                    }
                    ++kinds;
                    widest = std::max(widest, l.number("wide"));
                    off = off || l.has("aside") || l.has("toward");
                } else if (l.word != "group" && l.word != "stack" && l.word != "made" && l.word != "machine") {
                    ++dress;
                }
                off = off || l.free;
                glowing = glowing || l.word == "glow" || l.word == "screen" || l.word == "bank" || (l.word == "part" && (l.kind == "flame" || l.kind == "spark"));
            }
            tall += std::clamp(thing_height(r) / (thing_height(r) + widest * 1.5 + 1e-9), 0.0, 1.0);
            ornate += std::clamp(static_cast<double>(dress) / std::max(1, 2 * kinds), 0.0, 1.0);
            still += off ? 0.0 : 1.0;
            lit += glowing ? 1.0 : 0.0;
        }
        if (parts > 0) add(kRound, round / parts), add(kHeavy, heavy / parts);
        if (things > 0) add(kTall, tall / things), add(kOrnate, ornate / things), add(kOrder, still / things), add(kGlow, lit / things);
    }
    Leanings out;
    double* axes[6] = {&out.round, &out.tall, &out.heavy, &out.ornate, &out.order, &out.glow};
    for (int a = 0; a < 6; ++a) *axes[a] = count[a] > 0 ? sum[a] / count[a] : 0.5;
    out.pull = 0;
    return out;
}

}  // namespace spritegen::tiles
