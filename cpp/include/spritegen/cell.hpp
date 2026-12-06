// Small geometry types shared by the model and the skeleton creatures.
#pragma once

#include <cstdint>

namespace spritegen {

struct Vec2 {
    float x = 0, y = 0;
};

// Inclusive cell bounds; empty when x1 < x0.
struct Box {
    int x0 = 0, y0 = 0, x1 = -1, y1 = -1;
    bool empty() const { return x1 < x0; }
    int w() const { return x1 - x0 + 1; }
    int h() const { return y1 - y0 + 1; }
};

struct ModelCell {
    static constexpr uint8_t kClassicPupil = 1;  // darkened by the classic eye effect

    int16_t x, y;
    uint32_t rgba;     // colour as drawn (classic: incl. eye darkening)
    float shade = 0;   // lighting value 0..1 (enhanced style)
    uint8_t ramp = 0;  // palette ramp (enhanced style)
    uint8_t flags = 0;
};

}  // namespace spritegen
