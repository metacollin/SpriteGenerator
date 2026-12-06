// Exporter: the whole per-sprite pipeline (generate -> model -> animate ->
// render -> magnify -> encode) as a library, one instance per thread.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "spritegen/animation.hpp"
#include "spritegen/features.hpp"
#include "spritegen/generator.hpp"
#include "spritegen/hd.hpp"
#include "spritegen/image.hpp"
#include "spritegen/model.hpp"
#include "spritegen/pipeline.hpp"
#include "spritegen/render.hpp"
#include "spritegen/upscale.hpp"

namespace spritegen {

enum Format : uint32_t { kFmtPng = 1, kFmtStrip = 2, kFmtGif = 4, kFmtApng = 8 };
bool parse_formats(const std::string& list, uint32_t& out);

struct ExportSpec {
    Params params;
    Features features;
    AnimSpec anim;  // style None with frames > 1 means the classic bob
    Filter filter = Filter::Nearest;
    int scale = 1;
    int png_level = 6;
    uint32_t formats = kFmtPng;
    HdSpec hd;             // with filter == Hd (hd.scale is set from `scale`)
    int frame_threads = 1;  // > 1: render frames in parallel (useful for few, large sprites)
    // Game clips: when not empty, the output is a clip sheet (one row per
    // clip; `anim` only supplies amplitude / blink / glance), its JSON with
    // one frame tag per clip, and <seed>_<clip>.gif / .apng previews.
    std::vector<ClipSpec> clips;

    // Effective animation (resolves "frames > 1 without a style" to bob).
    AnimSpec effective_anim() const;
    // True when the output is produced by the original classic code path.
    bool classic_fast_path() const;
};

struct OutputFile {
    std::string ext;  // ".png", ".json", ".gif", ".apng"
    std::vector<uint8_t> bytes;
};

struct ExportOutput {
    std::string name;
    std::vector<OutputFile> files;
    Image tile;           // the still, or all frames as a strip (what --sheet packs)
    uint64_t digest = 0;  // image_hash(tile)
    int frames = 1;
};

class Exporter {
public:
    // Produces the sprite for `seed`. With want_files = false only `tile`,
    // `name` and `digest` are filled. Returns false if encoding failed.
    bool run(uint64_t seed, const ExportSpec& spec, ExportOutput& out, bool want_files);

private:
    bool run_clips(uint64_t seed, const ExportSpec& spec, ExportOutput& out, bool want_files);
    // the current animation's frames with the HD renderer (frames in parallel)
    void render_hd_frames(const SpriteModel& m, int threads, const Canvas& cv, std::vector<Image>& frames);
    SpriteGenerator gen_;
    SpritePipeline pipeline_;
    Animator anim_;
    Raster1x raster_;
    RasterHD hd_;
    FramePose pose_;
    Image frame_;
    std::vector<Image> frames_;
    std::vector<std::vector<Image>> clip_frames_;
};

}  // namespace spritegen
