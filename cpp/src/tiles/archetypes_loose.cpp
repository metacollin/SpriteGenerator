// Tile generator: the loose mode (see archetypes.hpp): a biome blended toward
// the generated biome of a seed, repaired by the rules of legibility; and
// freedom as text.
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <system_error>
#include <vector>

#include "archetypes_internal.hpp"
#include "spritegen/detmath.hpp"
#include "spritegen/palette.hpp"
#include "spritegen/rng.hpp"
#include "spritegen/tiles/archetypes.hpp"
#include "spritegen/tiles/core.hpp"
#include "spritegen/tiles/details.hpp"

namespace spritegen::tiles {

namespace {

// The shortest text that reads back as the same double.
std::string number_text(double v) {
    char buf[64];
    const auto [end, ec] = std::to_chars(buf, buf + sizeof buf, v == 0 ? 0.0 : v);
    return ec == std::errc() ? std::string(buf, end) : std::string("0");
}

// degrees, the short way round: in (-180, 180]
double turned(double d) {
    d = std::fmod(d, 360.0);
    if (d > 180) d -= 360;
    if (d <= -180) d += 360;
    return d;
}

double around(double h) {
    h = std::fmod(h, 360.0);
    return h < 0 ? h + 360.0 : h;
}

// From a to b by t: a at 0 and b at 1, to the bit.
double lerp(double a, double b, double t) { return t <= 0 ? a : (t >= 1 ? b : a + t * (b - a)); }
// ... a hue, the short way round
double lerp_hue(double a, double b, double t) { return t <= 0 ? a : (t >= 1 ? b : around(a + t * turned(b - a))); }

// A number rounded to a unit (0.001, 0.05, 10 ...), so that it is written short: 0.35, not 0.35000000000000003.
double rounded(double v, double unit) {
    if (unit >= 1) return std::round(v / unit) * unit;
    const double per = std::round(1.0 / unit);
    return std::round(v * per) / per;
}

// A sky blended in OKLab, written as lightness, chroma and hue.
SkyColour blend_sky(const SkyColour& a, const SkyColour& b, double t) {
    if (t >= 1) return b;
    const OkLab x = rgba_to_oklab(a.rgba()), y = rgba_to_oklab(b.rgba());
    const OkLch c = to_lch(OkLab{lerp(x.L, y.L, t), lerp(x.a, y.a, t), lerp(x.b, y.b, t)});
    SkyColour s;
    s.lch = true;
    s.L = std::clamp(rounded(c.L, 0.001), 0.0, 1.0);
    s.C = std::clamp(rounded(c.C, 0.001), 0.0, 0.5);
    s.H = around(rounded(c.h * 360.0, 0.1));
    if (s.H >= 360) s.H = 0;
    return s;
}

// The habit of a kind in a record: as listed, or 1 (as in its world).
Habit habit_of(const BiomeRecord& r, const std::string& kind) {
    for (const Habit& h : r.plenty)
        if (h.kind == kind) return h;
    Habit h;
    h.kind = kind;
    return h;
}

// `base` blended toward `target` (over the same world) by t.
BiomeRecord blend(const BiomeRecord& base, const BiomeRecord& target, double t) {
    BiomeRecord out = base;
    const int world = base.world;
    out.sky_high = blend_sky(base.sky_high, target.sky_high, t);
    out.sky_low = blend_sky(base.sky_low, target.sky_low, t);
    for (int k = 0; k < kStuffs; ++k) {
        const StuffShift &x = base.shift[static_cast<std::size_t>(k)], &y = target.shift[static_cast<std::size_t>(k)];
        StuffShift z;
        // the middle each turns its hues around, and where each takes it
        const double from_x = x.from_set ? x.from : stuff_hue(world, k), from_y = y.from_set ? y.from : stuff_hue(world, k);
        z.from_set = x.from_set || y.from_set;
        z.from = z.from_set ? lerp_hue(from_x, from_y, t) : 0;
        z.turn = x.turn || y.turn;
        z.hue = z.turn ? lerp_hue(x.turn ? x.hue : from_x, y.turn ? y.hue : from_y, t) : 0;
        z.spread = lerp(x.spread, y.spread, t);
        z.light_times = lerp(x.light_times, y.light_times, t);
        z.light_plus = lerp(x.light_plus, y.light_plus, t);
        z.chroma_times = lerp(x.chroma_times, y.chroma_times, t);
        z.chroma_plus = lerp(x.chroma_plus, y.chroma_plus, t);
        z.tint = lerp(x.tint, y.tint, t);
        // (a shift without a tint has no hue for it: it takes the other's)
        z.tint_hue = z.tint > 0 ? lerp_hue(x.tint > 0 ? x.tint_hue : y.tint_hue, y.tint > 0 ? y.tint_hue : x.tint_hue, t) : 0;
        z.contrast = lerp(x.contrast, y.contrast, t);
        if (t < 1) {
            // (numbers that read well when printed)
            for (double* v : {&z.spread, &z.light_times, &z.light_plus, &z.chroma_times, &z.chroma_plus, &z.tint, &z.contrast}) *v = rounded(*v, 0.001);
            for (double* h : {&z.from, &z.hue, &z.tint_hue}) {
                *h = around(rounded(*h, 0.1));
                if (*h >= 360) *h = 0;
            }
            for (double* v : {&z.light_plus, &z.chroma_plus}) *v = *v == 0 ? 0.0 : *v;
        }
        out.shift[static_cast<std::size_t>(k)] = z;
    }
    // the habits, in logarithms (none counts as a sixty-fourth, and what comes that low is none)
    out.plenty.clear();
    // (the habits of plants that are no kind of every world, the species of a flora: as the base has them)
    for (const Habit& h : base.plenty)
        if (std::find(detail_kinds().begin(), detail_kinds().end(), h.kind) == detail_kinds().end()) out.plenty.push_back(h);
    for (const std::string& kind : detail_kinds()) {
        const Habit a = habit_of(base, kind), b = habit_of(target, kind);
        if (a == b && a.times == 1 && a.wider == 0) continue;
        Habit h;
        h.kind = kind;
        if (t >= 1) h = b;
        else {
            const double floor = 1.0 / 64;
            const double v = detmath::exp2(lerp(detmath::log2(std::max(a.times, floor)), detmath::log2(std::max(b.times, floor)), t));
            h.times = v <= floor * 1.0001 ? 0.0 : rounded(v, 0.01);
            h.wider = static_cast<int>(std::lround(lerp(a.wider, b.wider, t)));
        }
        if (h.times == 1 && h.wider == 0) continue;
        out.plenty.push_back(h);
    }
    out.snow = t < 0.5 ? base.snow : target.snow;
    out.lamps = t < 0.5 ? base.lamps : target.lamps;
    return out;
}

struct LooseCache {
    std::mutex lock;
    std::map<std::string, int> numbers;
};

LooseCache& loose_cache() {
    static LooseCache c;
    return c;
}

}  // namespace

bool read_freedom(std::string_view text, Freedom& out, std::string& error) {
    std::vector<double> numbers;
    for (std::size_t pos = 0; pos < text.size();) {
        const std::size_t a = text.find_first_not_of(" \t", pos);
        if (a == std::string_view::npos) break;
        std::size_t e = text.find_first_of(" \t", a);
        if (e == std::string_view::npos) e = text.size();
        double v = 0;
        const auto [end, ec] = std::from_chars(text.data() + a, text.data() + e, v);
        if (ec != std::errc() || end != text.data() + e || !(v >= 0 && v <= 1)) {
            error = "'" + std::string(text.substr(a, e - a)) + "': freedom is a number from 0 to 1 (freedom 0.5), or two of them, for the biome and for the style (freedom 0.25 0.75)";
            return false;
        }
        numbers.push_back(v == 0 ? 0.0 : v);
        pos = e;
    }
    if (numbers.empty() || numbers.size() > 2) {
        error = "freedom is a number from 0 to 1 (freedom 0.5), or two of them, for the biome and for the style (freedom 0.25 0.75)";
        return false;
    }
    out.biome = numbers[0];
    out.style = numbers.size() == 2 ? numbers[1] : numbers[0];
    return true;
}

std::string write_freedom(const Freedom& f) { return f.biome == f.style ? number_text(f.biome) : number_text(f.biome) + " " + number_text(f.style); }

BiomeRecord loose_biome(const BiomeRecord& base, uint64_t seed, double freedom, int64_t style, int* rounds_out, int* draws_out) {
    const double t = std::clamp(freedom, 0.0, 1.0);
    if (draws_out) *draws_out = 1;
    if (!(t > 0)) {
        // the biome as it is, unless a loose style makes it break a rule: then it is repaired for that style
        BiomeRecord r = base;
        int rounds = 0;
        double least = 0;
        repair_by_rules(r, seed, style, rounds, least);
        if (rounds_out) *rounds_out = rounds;
        if (rounds == 0) return base;
        r.name = base.name + ", freedom 0, seed " + std::to_string(seed);
        r.note = base.name + " repaired for a loose style: " + generated_note(r, seed);
        return r;
    }
    BiomeRecord best;
    double best_least = -1e9;
    for (int attempt = 0; attempt < kDraws; ++attempt) {
        // the generated biome of the seed over the base's world; drawn again, that of a fork of the seed
        const uint64_t from = attempt == 0 ? seed : FeatureRng(seed, salt("loose biome")).fork(static_cast<uint64_t>(attempt)).next();
        BiomeRecord r = blend(base, generate_biome(from, base.world).record, t);
        r.name = base.name + ", freedom " + number_text(t) + ", seed " + std::to_string(seed);
        int rounds = 0;
        double least = 0;
        const bool ok = repair_by_rules(r, seed, style, rounds, least);
        if (ok || least > best_least) {
            best = r;
            best_least = least;
            if (rounds_out) *rounds_out = rounds;
            if (draws_out) *draws_out = attempt + 1;
        }
        if (ok) break;
    }
    no_dark_puddles(best);
    best.note = base.name + " loosened by " + number_text(t) + " toward " + generated_name(seed) + ": " + generated_note(best, seed);
    return best;
}

int loose_biome_number(const BiomeRecord& base, uint64_t seed, double freedom, int64_t style) {
    LooseCache& c = loose_cache();
    uint64_t bits = 0;
    std::memcpy(&bits, &freedom, sizeof bits);
    const std::string key = write_record(base) + "|" + std::to_string(seed) + "|" + std::to_string(bits) + "|" + std::to_string(style);
    {
        const std::lock_guard<std::mutex> hold(c.lock);
        const auto it = c.numbers.find(key);
        if (it != c.numbers.end()) return it->second;
    }
    const int number = register_biome(loose_biome(base, seed, freedom, style));
    const std::lock_guard<std::mutex> hold(c.lock);
    c.numbers.emplace(key, number);
    return number;
}

}  // namespace spritegen::tiles
