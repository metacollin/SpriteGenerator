// Eyes (and mouths) for the generated creatures.
//
// Holes that look like eyes (small, compact, high up on the body) become
// proper eyes: white sclera, coloured iris, dark pupil and a specular glint,
// drawn at the cell level with an open/closed state and a gaze direction so
// they can blink and look around. Sprites without such holes get eye sockets
// carved into the head area of the main body.
#pragma once

#include <cstdint>
#include <span>
#include <vector>

namespace spritegen {

struct SpriteModel;
struct Features;
struct ModelCell;
struct Ramps;

struct EyeState {
    float closure = 0;  // 0 open .. 1 closed
    float gx = 0, gy = 0;  // gaze direction, each in [-1, 1]
};

struct EyeDesc {
    int part = -1;
    double cx = 0, cy = 0;  // centre (cell coordinates; cx is mirror exact)
    float r = 0;           // radius sqrt(area / pi)
    int area = 0;
    int y_top = 0, y_bot = 0;
    uint8_t detail = 0;  // 0: bead, 1: small (sclera + pupil), 2: full (iris, pupil, glint)
    float glint_dx = -0.4f, glint_dy = -0.4f;  // towards the light, in iris radii
    uint32_t sclera = 0, sclera_shadow = 0, iris = 0, iris_dark = 0, pupil = 0, glint = 0, lid = 0, lash = 0;
};

// Classifies holes, creates eyes (carving sockets if needed) and mouths.
// Requires palette ramps (built here if missing).
void apply_eyes(SpriteModel& m, const Features& f);

// Removes the classic darkened-centre effect from holes (--eyes none).
void remove_classic_pupils(SpriteModel& m);

// Colour of an eye at a continuous position (cell coordinates), for the HD
// renderer. Returns 0 outside the eye's drawing (the caller clips to the hole).
uint32_t eye_color_at(const EyeDesc& e, int width, double x, double y, const EyeState& s);

// Colours of an eye's cells for a state, in the order of the part's cells.
void eye_colors(const SpriteModel& m, const EyeDesc& e, const EyeState& s, std::vector<uint32_t>& out);
// The same for any cells (e.g. an eye stamp that is not a model part); width
// is the sprite width (the mirror axis is at (width - 1) / 2).
void eye_colors(const EyeDesc& e, int width, std::span<const ModelCell> cells, const EyeState& s,
                std::vector<uint32_t>& out);

// Sets the colours of an eye (sclera, iris, pupil, glint, lid, lash) from
// the palette ramps.
void init_eye_colors(const Ramps& ramps, EyeDesc& e);

}  // namespace spritegen
