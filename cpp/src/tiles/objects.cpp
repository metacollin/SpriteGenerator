// Tile generator: objects that stand among the buildings (see objects.hpp).
// The kinds live in files of their own (objects_everyday.cpp); this one lists
// them and does what they share: their choices and checks, an object drawn
// alone, and all that stands on a map drawn together.
#include "spritegen/tiles/objects.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <map>
#include <string>
#include <vector>

#include "objects_internal.hpp"
#include "spritegen/rng.hpp"
#include "spritegen/tiles/details.hpp"

namespace spritegen::tiles {

namespace building_detail {

namespace {

const std::vector<const ObjectDef*>& defs() {
    static const std::vector<const ObjectDef*> all = {&crate_def(), &barrel_def(), &lamp_def(), &sign_def(), &goods_def()};
    return all;
}

std::string kind_names() {
    std::string s;
    for (const ObjectDef* d : defs()) s += (s.empty() ? "" : ", ") + std::string(d->info.name);
    return s;
}

Look look_of(const Tint& tint, int weather, int frame, uint64_t seed) {
    Look look;
    look.weather = std::clamp(weather, 0, 2);
    look.frame = ((frame % kSmokeFrames) + kSmokeFrames) % kSmokeFrames;
    const std::string_view biome = biome_of(tint).name;
    look.snowy = biome == "frost";
    look.dusk = biome == "twilight";
    look.seed = seed;
    return look;
}

}  // namespace

const ObjectDef* object_def(std::string_view name) {
    for (const ObjectDef* d : defs())
        if (name == d->info.name) return d;
    return nullptr;
}

void finish(Solids& so, int first) {
    so.shade(first, so.count());
    so.outline(first, so.count());
    so.shadow(first, so.count(), kThingShade, kThingShade2);
}

Image drawn_object(const Scale& S, const Building& s, const Tint& tint, const Inks& inks, int weather, int frame) {
    Pic p(S.T * s.w, S.T * s.h, S.px(kObjectReach));
    object_def(s.kind)->draw(S, p, s, look_of(tint, weather, frame, s.seed));
    return render(p.c, inks, sprite_smoothing(S.T));
}

}  // namespace building_detail

using namespace building_detail;

int object_reach(int tile) { return scale_of(tile).px(kObjectReach); }

const std::vector<ObjectKind>& object_kinds() {
    static const std::vector<ObjectKind> all = [] {
        std::vector<ObjectKind> out;
        for (const ObjectDef* d : defs()) out.push_back(d->info);
        return out;
    }();
    return all;
}

const ObjectKind* find_object_kind(std::string_view name) {
    for (const ObjectKind& k : object_kinds())
        if (name == k.name) return &k;
    return nullptr;
}

const std::vector<BuildingChoice>& object_choices(std::string_view kind) {
    static const std::map<std::string, std::vector<BuildingChoice>, std::less<>> all = [] {
        std::map<std::string, std::vector<BuildingChoice>, std::less<>> out;
        for (const ObjectDef* d : defs())
            for (const ObjectDef::Choice& c : d->choices) out[d->info.name].push_back(c.choice);
        return out;
    }();
    static const std::vector<BuildingChoice> none;
    const auto found = all.find(kind);
    return found == all.end() ? none : found->second;
}

int* object_choice(Building& b, std::string_view key) {
    const ObjectDef* d = object_def(b.kind);
    if (!d) return nullptr;
    for (const ObjectDef::Choice& c : d->choices)
        if (key == c.choice.key) return &(b.*c.field);
    return nullptr;
}

int object_choice(const Building& b, std::string_view key) {
    Building copy = b;
    const int* v = object_choice(copy, key);
    return v ? *v : -1;
}

bool check_object(const Building& b, int W, int H, std::string& error) {
    const ObjectDef* d = object_def(b.kind);
    if (!d) {
        error = "no kind of object called '" + b.kind + "' (there are: " + kind_names() + ")";
        return false;
    }
    const ObjectKind& k = d->info;
    const std::string name = "the " + b.kind + " at " + std::to_string(b.x) + ", " + std::to_string(b.y);
    if (b.w < k.min_w || b.h < k.min_h || b.w > k.max_w || b.h > k.max_h) {
        const std::string sizes = k.min_w == k.max_w && k.min_h == k.max_h ? std::to_string(k.w) + " x " + std::to_string(k.h) + " tiles"
                                                                             : std::to_string(k.min_w) + " x " + std::to_string(k.min_h) + " to " + std::to_string(k.max_w) +
                                                                                   " x " + std::to_string(k.max_h) + " tiles";
        const bool many = b.kind == "goods";  // (a kind that is named in the plural)
        error = name + (many ? " are " : " is ") + std::to_string(b.w) + " x " + std::to_string(b.h) + " tiles; " + (many ? b.kind + " are " : "a " + b.kind + " is ") +
                sizes;
        return false;
    }
    if (b.x < 0 || b.y < 0 || b.x + b.w > W || b.y + b.h > H) {
        error = name + " (" + std::to_string(b.w) + " x " + std::to_string(b.h) + " tiles) does not lie inside the map of " + std::to_string(W) + " x " +
                std::to_string(H) + " tiles";
        return false;
    }
    for (const ObjectDef::Choice& c : d->choices) {
        const int v = b.*c.field;
        if (v < -1 || v >= static_cast<int>(c.choice.values.size())) {
            error = name + ": its " + c.choice.key + " is " + std::to_string(v) + ", which is not one of the choices";
            return false;
        }
    }
    return true;
}

Building settled_object(const Building& b, uint64_t map_seed) {
    Building s = b;
    if (s.seed == 0) s.seed = mix64(map_seed ^ mix64(salt("object") + static_cast<uint64_t>(b.x) * 0x10001ull + static_cast<uint64_t>(b.y) * 0x1000193ull)) | 1;
    const ObjectDef* d = object_def(s.kind);
    if (!d) return s;
    FeatureRng rng(s.seed, salt(s.kind + "_choices"));
    d->settle(s, rng);
    return s;
}

Image draw_object(const Building& b, const Tint& tint, uint64_t map_seed, int weather, int frame, int tile) {
    const Building s = settled_object(b, map_seed);
    if (!object_def(s.kind)) return Image{};
    return drawn_object(scale_of(tile), s, tint, building_inks(tint), weather, frame);
}

std::vector<Box> object_ground(const Building& b) { return {{b.x, b.y, b.x + b.w, b.y + b.h}}; }

bool object_moves(const Building& b, const Tint& tint, uint64_t map_seed) {
    const Building s = settled_object(b, map_seed);
    const ObjectDef* d = object_def(s.kind);
    return d && d->moves(s, look_of(tint, 0, 0, s.seed));
}

int object_frames(const std::vector<Building>& objects, const Tint& tint, uint64_t map_seed) {
    for (const Building& b : objects)
        if (object_moves(b, tint, map_seed)) return kSmokeFrames;
    return 1;
}

std::vector<Box> object_keep_out(const std::vector<Building>& objects, uint64_t map_seed, int tile) {
    const Scale S = scale_of(tile);
    const int T = S.T, pad = S.px(4);
    std::vector<Box> out;
    for (const Building& b : objects) {
        const Building s = settled_object(b, map_seed);
        const ObjectDef* d = object_def(s.kind);
        if (!d) continue;
        // what it draws: its ground and what stands above it, and its shadow to the east and the south
        const int high = d->height(S, s);
        out.push_back({s.x * T - pad, s.y * T - high - pad, (s.x + s.w) * T + pad + static_cast<int>(std::ceil(kShadowEast * high)),
                       (s.y + s.h) * T + pad + static_cast<int>(std::ceil(kShadowSouth * high))});
    }
    return out;
}

Image draw_standing(const std::vector<Building>& buildings, const std::vector<Building>& objects, int W, int H, const Tint& tint, uint64_t map_seed, int weather,
                    int frame, int tile) {
    const Scale S = scale_of(tile);
    const int T = S.T, building_margin = S.px(kBuildingReach), object_margin = S.px(kObjectReach);
    Image img;
    img.resize(W * T, H * T);
    const Inks inks = building_inks(tint);
    struct Stand {
        Building b;
        bool object;
    };
    std::vector<Stand> all;
    for (const Building& b : buildings)
        if (kind_of(b.kind)) all.push_back({settled(b, map_seed), false});
    for (const Building& b : objects)
        if (object_def(b.kind)) all.push_back({settled_object(b, map_seed), true});
    std::vector<std::size_t> order(all.size());
    for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
        const Building &p = all[a].b, &q = all[b].b;
        return p.y + p.h != q.y + q.h ? p.y + p.h < q.y + q.h : p.x < q.x;
    });
    // what lies behind everything else first (the far sides of town walls), then all from north to south
    for (const std::size_t i : order) {
        const Stand& s = all[i];
        if (!s.object && kind_of(s.b.kind)->has_back)
            over_at(img, drawn(S, s.b, tint, inks, weather, frame, 1), s.b.x * T - building_margin, s.b.y * T - building_margin);
    }
    for (const std::size_t i : order) {
        const Stand& s = all[i];
        if (s.object) over_at(img, drawn_object(S, s.b, tint, inks, weather, frame), s.b.x * T - object_margin, s.b.y * T - object_margin);
        else over_at(img, drawn(S, s.b, tint, inks, weather, frame, kind_of(s.b.kind)->has_back ? 2 : 0), s.b.x * T - building_margin, s.b.y * T - building_margin);
    }
    return img;
}

int standing_frames(const std::vector<Building>& buildings, const std::vector<Building>& objects, const Tint& tint, uint64_t map_seed) {
    return std::max(building_frames(buildings, map_seed), object_frames(objects, tint, map_seed));
}

}  // namespace spritegen::tiles
