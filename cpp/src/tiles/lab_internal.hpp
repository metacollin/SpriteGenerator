// Tile generator: what the lab's source files share.
#pragma once

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include "spritegen/tiles/core.hpp"
#include "spritegen/tiles/lab.hpp"
#include "spritegen/tiles/preview.hpp"

namespace spritegen::tiles::labdetail {

// the two colours of raw pictures
constexpr uint32_t kOff = 0xFF33282Au, kOn = 0xFFD9E6ECu;

inline std::vector<uint32_t> two() { return {kOff, kOn}; }

inline std::vector<uint32_t> three() { return {kOff, lch(0.60, 0.09, 50), kOn}; }

// state 0 dark, the others round the hue circle
inline std::vector<uint32_t> wheel(int states) {
    std::vector<uint32_t> c;
    for (int s = 0; s < states; ++s) c.push_back(lch(0.42 + 0.42 * s / std::max(1, states - 1), 0.11, 20.0 + 300.0 * s / states));
    return c;
}

inline std::vector<uint32_t> greys(int states) {
    std::vector<uint32_t> c;
    for (int s = 0; s < states; ++s) c.push_back(lch(0.22 + 0.68 * s / std::max(1, states - 1), 0.02, 80));
    return c;
}

inline std::string fmt(const char* f, double a = 0, double b = 0, double c = 0, double d = 0) {
    char buf[160];
    std::snprintf(buf, sizeof buf, f, a, b, c, d);
    return buf;
}

inline std::vector<uint8_t> row_random(int w, int colours, FeatureRng r) {
    std::vector<uint8_t> row(static_cast<std::size_t>(w));
    for (auto& c : row) c = static_cast<uint8_t>(r.below(colours));
    return row;
}

// `motif` (colours as digits) once every `period` cells
inline std::vector<uint8_t> row_periodic(int w, int period, const char* motif) {
    std::vector<uint8_t> row(static_cast<std::size_t>(w), 0);
    for (int x = 0; x < w; x += period)
        for (int k = 0; motif[k]; ++k) row[static_cast<std::size_t>((x + k) % w)] = static_cast<uint8_t>(motif[k] - '0');
    return row;
}

// The sheets of one run of the lab, and the sheet that is being filled.
struct Lab {
    uint64_t seed;
    std::vector<LabSheet> sheets;
    std::vector<SheetItem> items;

    FeatureRng rng(const char* name, uint64_t key = 0) const { return FeatureRng(seed, salt(name)).fork(key); }

    void add(Image img, std::vector<std::string> caption, int zoom = 0) {
        SheetItem it;
        it.image = std::move(img);
        it.caption = std::move(caption);
        it.zoom = zoom;
        items.push_back(std::move(it));
    }
    void finish(const char* name, const char* title, int columns, int zoom) {
        SheetOptions o;
        o.columns = columns;
        o.zoom = zoom;
        sheets.push_back({name, make_sheet(title, items, o)});
        items.clear();
    }
};

// The studies: layouts of the raw sheets drawn the way a material would draw them.
void lab_studies(Lab& lab);

}  // namespace spritegen::tiles::labdetail
