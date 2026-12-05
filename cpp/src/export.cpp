#include "spritegen/export.hpp"

#include <sstream>

#include "spritegen/gif.hpp"
#include "spritegen/png.hpp"
#include "spritegen/sheet.hpp"

namespace spritegen {

bool parse_formats(const std::string& list, uint32_t& out) {
    out = 0;
    std::stringstream ss(list);
    std::string item;
    while (std::getline(ss, item, ',')) {
        if (item == "png")
            out |= kFmtPng;
        else if (item == "strip")
            out |= kFmtStrip;
        else if (item == "gif")
            out |= kFmtGif;
        else if (item == "apng")
            out |= kFmtApng;
        else
            return false;
    }
    return out != 0;
}

AnimSpec ExportSpec::effective_anim() const {
    AnimSpec a = anim;
    if (a.style == AnimStyle::None && a.frames > 1) a.style = AnimStyle::Bob;
    if (a.style == AnimStyle::None) a.frames = 1;
    return a;
}

bool ExportSpec::classic_fast_path() const {
    const AnimSpec a = effective_anim();
    return features.is_classic() && (a.style == AnimStyle::None || a.style == AnimStyle::Bob) &&
           filter == Filter::Nearest && formats == kFmtPng;
}

bool Exporter::run(uint64_t seed, const ExportSpec& spec, ExportOutput& out, bool want_files) {
    out.files.clear();
    const AnimSpec anim = spec.effective_anim();

    if (spec.classic_fast_path()) {
        // exactly the original code path
        gen_.generate(seed, spec.params);
        out.name = gen_.name();
        const int frames = anim.style == AnimStyle::Bob ? Animator::default_frames(AnimStyle::Bob) : 1;
        const int n = anim.frames > 0 ? anim.frames : frames;
        if (anim.style == AnimStyle::Bob && n > 1)
            gen_.render_strip(out.tile, n, anim.amplitude);
        else
            gen_.render(out.tile);
        if (spec.scale > 1) out.tile = upscale(out.tile, spec.scale);
        out.frames = anim.style == AnimStyle::Bob ? n : 1;
        out.digest = image_hash(out.tile);
        if (want_files) {
            out.files.push_back(OutputFile{".png", encode_png(out.tile, spec.png_level)});
            if (out.files.back().bytes.empty()) return false;
        }
        return true;
    }

    const SpriteModel& model = pipeline_.build(seed, spec.params, spec.features);
    out.name = model.name;
    anim_.setup(model, anim);
    const int n = anim_.frames();
    frames_.resize(n);
    for (int f = 0; f < n; ++f) {
        anim_.pose(f, pose_);
        raster_.render(model, pose_, anim_.canvas(), frame_);
        if (!upscale_filtered(frame_, spec.filter, spec.scale, frames_[f])) return false;
    }
    out.frames = n;
    out.tile = n > 1 ? make_strip(frames_) : frames_[0];
    out.digest = image_hash(out.tile);
    if (!want_files) return true;

    if (spec.formats & (kFmtPng | kFmtStrip)) {
        out.files.push_back(OutputFile{".png", encode_png(out.tile, spec.png_level)});
        if (out.files.back().bytes.empty()) return false;
    }
    if (spec.formats & kFmtStrip) {
        SheetMeta meta;
        meta.image = std::to_string(seed) + ".png";
        meta.width = out.tile.width;
        meta.height = out.tile.height;
        const std::vector<int> ms = frame_durations_ms(n, anim.fps);
        for (int f = 0; f < n; ++f)
            meta.frames.push_back(
                SheetFrame{f * frames_[0].width, 0, frames_[0].width, frames_[0].height, ms[f]});
        meta.tag = anim_name(anim.style);
        const Canvas& cv = anim_.canvas();
        meta.pivot_x = frames_[0].width / 2;
        meta.pivot_y = (cv.oy + model.height) * spec.scale;
        meta.seed = seed;
        meta.name = out.name;
        meta.style = style_name(spec.features.style);
        meta.body = body_name(spec.features.body);
        meta.anim = anim_name(anim.style);
        meta.fps = anim.fps;
        meta.cycles = anim_.cycles();
        meta.scale = spec.scale;
        const std::string json = aseprite_json(meta);
        out.files.push_back(OutputFile{".json", std::vector<uint8_t>(json.begin(), json.end())});
    }
    if (spec.formats & kFmtGif) {
        out.files.push_back(OutputFile{".gif", encode_gif(frames_, frame_delays_cs(n, anim.fps))});
        if (out.files.back().bytes.empty()) return false;
    }
    if (spec.formats & kFmtApng) {
        std::vector<ApngFrame> af;
        const bool integral = anim.fps == static_cast<double>(static_cast<int>(anim.fps)) && anim.fps >= 1 &&
                              anim.fps <= 65535;
        const std::vector<int> ms = frame_durations_ms(n, anim.fps);
        for (int f = 0; f < n; ++f)
            af.push_back(integral ? ApngFrame{&frames_[f], 1, static_cast<uint16_t>(anim.fps)}
                                  : ApngFrame{&frames_[f], static_cast<uint16_t>(ms[f]), 1000});
        out.files.push_back(OutputFile{".apng", encode_apng(af, 0, spec.png_level)});
        if (out.files.back().bytes.empty()) return false;
    }
    return true;
}

}  // namespace spritegen
