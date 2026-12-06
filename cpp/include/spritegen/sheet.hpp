// Sprite strips and Aseprite-compatible JSON metadata for game engines.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "spritegen/image.hpp"

namespace spritegen {

// Frame durations for `frames` frames at `fps`, rounded so that the running
// total never drifts: d_i = round(U*(i+1)/fps) - round(U*i/fps).
std::vector<int> frame_durations_ms(int frames, double fps);
std::vector<uint16_t> frame_delays_cs(int frames, double fps);  // GIF; at least 2 cs

// Frames side by side, left to right.
Image make_strip(const std::vector<Image>& frames);
// Rows of frames (row r holds rows[r] left to right; all frames the same
// size); the cells right of a shorter row stay transparent.
Image make_sheet(const std::vector<std::vector<Image>>& rows);

struct SheetFrame {
    int x = 0, y = 0, w = 0, h = 0;
    int duration_ms = 100;
};

struct SheetMeta {
    std::string image;          // image file name
    int width = 0, height = 0;  // image size
    std::vector<SheetFrame> frames;
    std::string tag = "anim";   // animation (frame tag) name
    int pivot_x = 0, pivot_y = 0;  // origin inside a frame (feet / bottom centre)
    // spritegen specific
    uint64_t seed = 0;
    std::string name, style, body, anim;
    double fps = 12;
    int cycles = 0;
    int scale = 1;
};

// Aseprite "array" JSON layout (frames + meta.frameTags + meta.slices).
std::string aseprite_json(const SheetMeta& meta);

// One clip (a row) of a clip sheet.
struct SheetClip {
    std::string name;
    int from = 0, to = 0;  // indices into SheetMeta::frames
    int row = 0;
    double fps = 12;
    bool loop = true;
    int cycles = 1;
    std::string motion;
    double gain = 1;
    std::vector<std::pair<std::string, int>> events;  // name, frame within the clip
};

// A clip sheet: frames named "<clip> <i>", one frame tag per clip (one-shots
// with "repeat": "1"), the origin slice, and meta.spritegen with the clip
// list (version "3"). `view` and the 1x canvas size are recorded too.
std::string aseprite_clip_json(const SheetMeta& meta, const std::vector<SheetClip>& clips, const std::string& view,
                               int canvas_w, int canvas_h);

std::string json_escape(const std::string& s);

}  // namespace spritegen
