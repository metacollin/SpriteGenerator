// Tile generator: full-colour painting.
//
// A material owns a few colour ramps of nine tones each. Everything is first
// drawn as "ink": which ramp, and which tone on it. Shadows and highlights
// move a pixel along its own ramp, so they keep the ramp's hue drift (shadows
// toward blue-violet, lights toward yellow) instead of going grey. Only the
// last steps blend colours, in OKLab: anti-aliasing and translucent layers.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "spritegen/image.hpp"

namespace spritegen::tiles {

constexpr int kTones = 9;
constexpr int kMidTone = 5;  // the tone a ramp is built around

// Nine tones, dark to light: 0 outline and crevice, 1-2 shadow, 3-4 dark
// half-tones, 5 the surface in plain light, 6-7 lights, 8 glint.
typedef std::array<uint32_t, kTones> Ramp;

// A ramp around the colour (L, C, hue in degrees) at tone 5.
//   contrast  scales the lightness steps
//   drift     scales the hue shift (0: every tone has the same hue)
Ramp make_ramp(double L, double C, double hue_deg, double contrast = 1.0, double drift = 1.0);

// Kind of a pixel that selective anti-aliasing never touches.
constexpr uint8_t kCrisp = 255;

struct Ink {
    uint8_t ramp = 0;
    uint8_t tone = kMidTone;
    // What the pixel belongs to, in a material's own numbering, ordered from
    // ground to figure: 0 for what lies lowest (joints, mortar, the water's
    // surface), higher numbers for what stands out against it (stones, brick
    // faces, wave lines). Selective anti-aliasing smooths only edges between
    // different kinds, and puts its in-between pixels on the lower kind, so
    // that the figure keeps its colour. kCrisp marks details that are left
    // alone (blades, petals, glints).
    uint8_t kind = 0;
    bool operator==(const Ink& o) const { return ramp == o.ramp && tone == o.tone && kind == o.kind; }
};

// The colours of one material.
struct Inks {
    std::vector<Ramp> ramps;
    uint32_t colour(Ink i) const { return ramps[i.ramp][i.tone]; }
    int add(const Ramp& r) {
        ramps.push_back(r);
        return static_cast<int>(ramps.size()) - 1;
    }
};

// A picture in ink. With wrap it is a torus; without, reads beyond the edge
// give the nearest edge pixel and writes beyond it are dropped.
struct Canvas {
    int w = 0, h = 0;
    bool wrap = true;
    std::vector<Ink> px;
    Canvas() = default;
    Canvas(int w_, int h_, Ink fill, bool wrap_ = true) : w(w_), h(h_), wrap(wrap_), px(static_cast<std::size_t>(w_) * h_, fill) {}
    bool has(int x, int y) const { return wrap || (x >= 0 && y >= 0 && x < w && y < h); }
    std::size_t idx(int x, int y) const {
        if (wrap) {
            x %= w;
            y %= h;
            if (x < 0) x += w;
            if (y < 0) y += h;
        } else {
            x = x < 0 ? 0 : (x >= w ? w - 1 : x);
            y = y < 0 ? 0 : (y >= h ? h - 1 : y);
        }
        return static_cast<std::size_t>(y) * w + x;
    }
    Ink get(int x, int y) const { return px[idx(x, y)]; }
    void set(int x, int y, Ink i) {
        if (has(x, y)) px[idx(x, y)] = i;
    }
    // moves the pixel along its own ramp
    void tone(int x, int y, int delta) {
        if (!has(x, y)) return;
        Ink& i = px[idx(x, y)];
        const int t = i.tone + delta;
        i.tone = static_cast<uint8_t>(t < 0 ? 0 : (t >= kTones ? kTones - 1 : t));
    }
};

Image resolve(const Canvas& c, const Inks& inks);

// a mixed with b: t = 0 gives a, t = 1 gives b (in OKLab; alpha taken from a)
uint32_t mix(uint32_t a, uint32_t b, double t);

// Anti-aliasing in the manner of hand pixel art: where an edge runs straight
// for a few pixels and then steps, the pixels next to the step take an
// in-between colour, at most two per step. Diagonals, single pixels and tight
// curves are left crisp, and lines one pixel thick keep their full colour
// (their in-between pixels fall beside them). Reach: max_run + 1 pixels.
enum class Smooth {
    none,
    selective,  // only edges between pixels of different kinds
    full,       // every edge with enough contrast (between kinds, still only the lower kind takes in-between pixels)
};
struct SmoothOptions {
    Smooth mode = Smooth::selective;
    double min_contrast = 0.04;  // OKLab distance below which an edge is left alone
    int min_run = 3;             // shorter runs are left alone
    int max_run = 4;             // runs are measured this far to either side
    double strength = 1.0;       // scales the in-between weights
};
void antialias(Image& img, const Canvas& c, const SmoothOptions& o = {});

}  // namespace spritegen::tiles
