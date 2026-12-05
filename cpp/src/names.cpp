// NameGenerator.gd
#include <array>
#include <string>
#include <string_view>
#include <vector>

#include "spritegen/generator.hpp"

namespace spritegen {

namespace {

constexpr std::string_view kMaterials[] = {
    "Bone", "Snow", "Boxwood", "Graphite", "Stone", "Wooden", "Water", "Ice",
    "Birch", "Air", "Crystal", "Magma", "Steel", "Metal", "Plastic", "Concrete",
    "Glass", "Paper", "Aluminium", "Titanium", "Leather", "Quartz", "Mineral"};
constexpr std::string_view kFoods[] = {
    "Beet", "Broccoli", "Celery", "Fish", "Cabbage", "Corn", "Dandelion", "Vanilla",
    "Chocolate", "Lemon", "Coconut", "Strawberry", "Fiddlehead", "Grape", "Cheese", "Cake",
    "Zucchini", "Lettuce", "Spinach", "Salt", "Turnip", "Banana", "Cucumber", "Pumpkin",
    "Squash", "Tomato", "Pepper", "Artichoke", "Sunflower", "Asparagus", "Onion", "Shallot",
    "Meat", "Herb", "Tofu", "Bread", "Rice", "Carrot", "Mushroom", "Bun",
    "Milk", "Cereal", "Dumpling", "Sushi", "Spaghetti", "Meatball", "Apple Pie", "Dave"};
constexpr std::string_view kFlavors[] = {"Sweet", "Sour", "Spicy", "Hot",
                                         "Salty", "Bitter", "Disgusting", "Cheesy"};
constexpr std::string_view kSizes[] = {"Big", "Small", "Tiny", "Huge", "Massive", "Short", "Grand"};
constexpr std::string_view kProperties[] = {
    "Colorful", "Destructive", "Mysterious", "Healing", "Chaotic", "Floating", "Heavy", "Deep",
    "Hateful", "Unique", "Heavenly", "Radioactive", "Toxic", "Burning", "Freezing", "Beautiful",
    "Ugly", "Cold", "Great", "Terrible", "Light", "Dark"};
constexpr std::string_view kColors[] = {"Red", "Green", "Blue", "Yellow", "Orange", "Pink",
                                        "Purple", "Cyan", "Magenta", "Black", "White", "Gray"};
constexpr std::string_view kAges[] = {"Old", "Fresh", "Crusty", "New", "Ancient",
                                      "Broken", "Fossilized", "Crisp", "Aged", "Fermented"};
constexpr std::string_view kThings[] = {
    "Feather", "Sandals", "Gem", "Orb", "Dust", "Book", "Amulet", "Heart",
    "Finger", "Pencil", "Weapon", "Vitamins", "Calculator", "Cloud", "Overlord", "Bottle",
    "Branch", "Bag", "Alien", "Fire", "Fork", "Sculpture", "Soul", "Toothbrush"};
constexpr std::string_view kOther[] = {
    "Destruction", "Chaos", "Equality", "Electricity", "Speed", "Mutations", "Agression",
    "Worship", "Silence", "Illusion", "Purifying", "Growing", "Breaking", "Secrets"};

enum TextAdd { kAddMaterials, kAddFoods, kAddFlavors, kAddSizes, kAddProperties, kAddColors, kAddAges };
// "colors" is deliberately not in the list in the original.
constexpr TextAdd kCanAdd[] = {kAddMaterials, kAddFoods, kAddFlavors, kAddSizes, kAddProperties, kAddAges};

template <typename T, std::size_t N>
const T& pick(GodotRandom& rng, const T (&arr)[N]) {
    return arr[rng.randi() % N];
}

bool chance(GodotRandom& rng, double c) { return rng.rand_range(0.0, 1.0) < c; }

}  // namespace

std::string generate_name(GodotRandom& rng) {
    std::string name;
    std::vector<TextAdd> added;
    auto has = [&](TextAdd t) {
        for (TextAdd a : added)
            if (a == t) return true;
        return false;
    };
    for (int i = 0; i < 2; ++i) {
        const TextAdd add = pick(rng, kCanAdd);
        // GDScript `and` short-circuits, so the chance roll only happens when
        // the first condition holds.
        if (added.empty() && chance(rng, 0.9)) {
            added.push_back(add);
        } else if (!has(add) && chance(rng, 0.4)) {
            added.push_back(add);
        }
    }

    auto append = [&](std::string_view s) {
        name += s;
        name += ' ';
    };
    if (has(kAddSizes)) append(pick(rng, kSizes));
    if (has(kAddAges)) append(pick(rng, kAges));
    if (has(kAddColors)) append(pick(rng, kColors));
    if (has(kAddProperties)) append(pick(rng, kProperties));
    if (has(kAddFlavors)) append(pick(rng, kFlavors));
    if (has(kAddMaterials)) append(pick(rng, kMaterials));

    if (chance(rng, 0.2)) {
        name += pick(rng, kThings);
        name += " of ";
        name += pick(rng, kOther);
    } else if (chance(rng, 0.5)) {
        name += pick(rng, kFoods);
    } else {
        name += pick(rng, kThings);
    }
    return name;
}

}  // namespace spritegen
