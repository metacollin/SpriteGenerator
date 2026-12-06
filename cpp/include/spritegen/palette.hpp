// Perceptual colour (OKLab / OKLCH, Bjorn Ottosson) and palette ramps for the
// enhanced style. Everything uses detmath, so results are bit-identical on
// every platform.
#pragma once

#include <cstdint>
#include <utility>
#include <vector>

namespace spritegen {

struct SpriteModel;
struct Features;

struct OkLab {
    double L = 0, a = 0, b = 0;
};
struct OkLch {
    double L = 0, C = 0, h = 0;  // h in turns
};

OkLab linear_srgb_to_oklab(double r, double g, double b);
void oklab_to_linear_srgb(const OkLab& c, double& r, double& g, double& b);
OkLab rgba_to_oklab(uint32_t rgba);  // 8-bit sRGB

// Memoizes rgba_to_oklab for the handful of colours a sprite uses.
class OkLabCache {
public:
    OkLab get(uint32_t rgba);

private:
    std::vector<std::pair<uint32_t, OkLab>> entries_;
};
OkLch to_lch(const OkLab& c);
OkLab to_lab(const OkLch& c);
// Converts to 8-bit sRGB (alpha 255), reducing chroma until the colour fits
// the sRGB gamut.
uint32_t lch_to_rgba(OkLch c);
bool lch_in_gamut(const OkLch& c);
double delta_e(const OkLab& x, const OkLab& y);

// Ramps (dark -> light) used by the enhanced style.
struct Ramps {
    std::vector<uint32_t> body, belly, accent, hole;
    std::vector<uint32_t> keratin;  // horn, beak, claws (skeleton creatures)
    uint32_t outline_shadow = 0xFF000000u;
    uint32_t outline_lit = 0xFF000000u;
    uint32_t sclera = 0xFFFFFFFFu, pupil = 0xFF000000u, glint = 0xFFFFFFFFu;
    OkLch base, accent_base;  // the hues the ramps were built around
};

// Builds ramps from the model's classic colours (so a seed keeps its hues).
void build_ramps(const SpriteModel& m, const Features& f, Ramps& out);

}  // namespace spritegen
