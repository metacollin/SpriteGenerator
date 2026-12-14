// Tile generator checks for plants as records (see flora.hpp):
//  * flora_kinds: the built-in species are told apart by their outlines. The measure: of a plant drawn top-down on
//    tiles of 32 pixels, on bare ground, the pixels of its ink are laid on a grid of 8 by 8 cells that spans its own
//    box; what is measured is how full each cell is (the outline, whatever its size), how wide and how tall the box
//    is in tiles, how much of the box is open sky enclosed by ink (the eye of a ring), and how much of its ink is
//    bark. Two plants are as far apart as these numbers differ. By this measure the individuals of one species are
//    nearer to each other than to those of any other species, for every pair of species: the mean distance within
//    each of the two is below the mean distance between them.
//    A species without order (`order` below a half: the tangle) is the one exception, and by its design: where every
//    arm leaves the stem, which way and how long is the individual's, so no two of them are alike. Such a species is
//    told from another by that other's likeness (the individuals of the other are nearer to each other than to
//    any of the tangle's), and it is known by its own unlikeness: its individuals are further apart among themselves
//    than those of any species that grows in order.
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "check.hpp"
#include "spritegen/tiles.hpp"
#include "spritegen/tiles/flora.hpp"

using namespace spritegen;
using namespace spritegen::tiles;

namespace {

constexpr int kGrid = 8;

// What is measured of a picture: the numbers of the outline.
struct Outline {
    double cell[kGrid * kGrid] = {};  // how full each cell of its box is, 0 to 1
    double wide = 0, tall = 0;        // its box, in tiles
    double eye = 0;                   // the share of its box that is open and enclosed by its ink
    double bark = 0;                  // the share of its ink that is bark
};

bool ink(const Image& img, int x, int y) { return x >= 0 && y >= 0 && x < img.width && y < img.height && (img.get(x, y) >> 24) == 255; }

Outline outline_of(const PlantPicture& p, int tile) {
    const Image& img = p.image;
    Outline o;
    int x0 = img.width, x1 = -1, y0 = img.height, y1 = -1;
    for (int y = 0; y < img.height; ++y)
        for (int x = 0; x < img.width; ++x)
            if (ink(img, x, y)) x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
    if (x1 < 0) return o;
    const int w = x1 - x0 + 1, h = y1 - y0 + 1;
    o.wide = w / static_cast<double>(tile), o.tall = h / static_cast<double>(tile);
    // how full the cells are: every pixel of the box falls into one cell
    double all[kGrid * kGrid] = {};
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const int c = (y * kGrid / h) * kGrid + x * kGrid / w;
            all[c] += 1;
            o.cell[c] += ink(img, x0 + x, y0 + y);
        }
    for (int c = 0; c < kGrid * kGrid; ++c) o.cell[c] = all[c] > 0 ? o.cell[c] / all[c] : 0;
    // the open pixels of the box that cannot be reached from its border, by edges
    std::vector<uint8_t> reached(static_cast<std::size_t>(w + 2) * (h + 2), 0);
    std::vector<int> open = {0};
    reached[0] = 1;
    while (!open.empty()) {
        const int at = open.back();
        open.pop_back();
        static const int kDx[4] = {1, -1, 0, 0}, kDy[4] = {0, 0, 1, -1};
        for (int k = 0; k < 4; ++k) {
            const int i = at % (w + 2) + kDx[k], j = at / (w + 2) + kDy[k];
            if (i < 0 || j < 0 || i >= w + 2 || j >= h + 2 || reached[static_cast<std::size_t>(j) * (w + 2) + i] || ink(img, x0 + i - 1, y0 + j - 1)) continue;
            reached[static_cast<std::size_t>(j) * (w + 2) + i] = 1;
            open.push_back(j * (w + 2) + i);
        }
    }
    long enclosed = 0;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) enclosed += !ink(img, x0 + x, y0 + y) && !reached[static_cast<std::size_t>(y + 1) * (w + 2) + x + 1];
    o.eye = enclosed / static_cast<double>(w * h);
    o.bark = p.bark + p.leaf > 0 ? p.bark / static_cast<double>(p.bark + p.leaf) : 0;
    return o;
}

// How far two outlines are apart.
double apart(const Outline& a, const Outline& b) {
    double cells = 0;
    for (int c = 0; c < kGrid * kGrid; ++c) cells += std::abs(a.cell[c] - b.cell[c]);
    cells /= kGrid * kGrid;
    return cells + 0.5 * std::abs(a.wide - b.wide) + 0.5 * std::abs(a.tall - b.tall) + 2.0 * std::abs(a.eye - b.eye) + 0.5 * std::abs(a.bark - b.bark);
}

}  // namespace

TEST_SUITE(flora_kinds) {
    const std::vector<PlantRecord>& all = builtin_plants();
    const Tint tint{0, 1, 0};
    // the individuals of every species, of two seeds
    std::vector<std::vector<Outline>> outlines(all.size());
    for (std::size_t k = 0; k < all.size(); ++k)
        for (const uint64_t seed : {1, 2})
            for (int i = 0; i < kIndividuals; ++i) outlines[k].push_back(outline_of(draw_plant(all[k], tint, seed, i, View::top, 32, kOnBare), 32));
    const auto mean_apart = [&](std::size_t a, std::size_t b) {
        double sum = 0;
        long n = 0;
        for (std::size_t i = 0; i < outlines[a].size(); ++i)
            for (std::size_t j = 0; j < outlines[b].size(); ++j) {
                if (a == b && i >= j) continue;
                sum += apart(outlines[a][i], outlines[b][j]);
                ++n;
            }
        return n ? sum / static_cast<double>(n) : 0.0;
    };
    std::vector<double> within(all.size());
    for (std::size_t k = 0; k < all.size(); ++k) within[k] = mean_apart(k, k);
    const auto wild = [&](std::size_t k) { return all[k].order < 0.5; };
    long pairs = 0, mixed = 0, wilds = 0;
    double tightest = 1e9, loosest = 0;
    std::string tightest_pair;
    for (std::size_t k = 0; k < all.size(); ++k)
        if (!wild(k)) loosest = std::max(loosest, within[k]);
    for (std::size_t a = 0; a < all.size(); ++a) {
        if (wild(a)) {
            ++wilds;
            CHECK(within[a] > loosest, "%s grows without order, yet its individuals are as alike (%.3f apart) as those of a species in order (%.3f)", all[a].name.c_str(), within[a], loosest);
        }
        for (std::size_t b = a + 1; b < all.size(); ++b) {
            // (of a pair with one species without order, the likeness of the other tells them apart)
            const double between = mean_apart(a, b), inside = wild(a) && !wild(b) ? within[b] : wild(b) && !wild(a) ? within[a] : std::max(within[a], within[b]);
            ++pairs;
            mixed += !(inside < between);
            CHECK(inside < between, "%s and %s are not told apart: their individuals are %.3f apart, those of %s %.3f among themselves and those of %s %.3f", all[a].name.c_str(),
                  all[b].name.c_str(), between, all[a].name.c_str(), within[a], all[b].name.c_str(), within[b]);
            if (between / std::max(inside, 1e-9) < tightest) tightest = between / std::max(inside, 1e-9), tightest_pair = all[a].name + " and " + all[b].name;
        }
    }
    CHECK(pairs == static_cast<long>(all.size() * (all.size() - 1) / 2) && pairs >= 91, "%ld pairs of species", pairs);
    CHECK(wilds >= 1 && wilds * 8 <= static_cast<long>(all.size()), "%ld of %zu species grow without order: a few, so that the rule of likeness holds for nearly all pairs", wilds, all.size());
    if (sgtest::print_mode())
        std::printf("flora_kinds: %ld pairs, %ld not told apart; the nearest two are %s (%.2f times as far apart as among themselves); %ld species without order\n", pairs, mixed,
                    tightest_pair.c_str(), tightest, wilds);
}
