#include "spritegen/export.hpp"

#include <algorithm>
#include <sstream>
#include <thread>

#include "spritegen/clips.hpp"
#include "spritegen/gif.hpp"
#include "spritegen/palette.hpp"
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
           filter == Filter::Nearest && formats == kFmtPng && clips.empty();
}

void Exporter::render_hd_frames(const SpriteModel& model, int threads, const Canvas& cv, std::vector<Image>& frames) {
    const int n = anim_.frames();
    frames.resize(n);
    const auto work = [&](int first, int step) {
        FramePose pose;
        for (int f = first; f < n; f += step) {
            anim_.pose(f, pose);
            hd_.render(model, pose, cv, frames[f]);
        }
    };
    threads = std::clamp(threads, 1, n);
    std::vector<std::thread> pool;
    for (int t = 1; t < threads; ++t) pool.emplace_back(work, t, threads);
    work(0, threads);
    for (auto& t : pool) t.join();
}

bool Exporter::run_clips(uint64_t seed, const ExportSpec& spec, ExportOutput& out, bool want_files) {
    pipeline_.build(seed, spec.params, spec.features);
    SpriteModel& model = pipeline_.model();
    if (model.ramps.body.empty()) build_ramps(model, spec.features, model.ramps);  // hurt flash colours
    out.name = model.name;
    const AnimSpec base = spec.anim;
    const Canvas cv = canvas_for_clips(spec.clips, base, model.width, model.height);
    const bool hd = spec.filter == Filter::Hd;
    if (hd) {
        HdSpec hs = spec.hd;
        hs.scale = std::max(2, spec.scale);
        hd_.prepare(model, hs);
    }
    const std::size_t nc = spec.clips.size();
    clip_frames_.resize(nc);
    std::vector<ClipInfo> infos(nc);
    int total = 0;
    for (std::size_t ci = 0; ci < nc; ++ci) {
        std::vector<Image>& fr = clip_frames_[ci];
        fit_clip(anim_, raster_, model, spec.clips[ci], base, cv, hd ? nullptr : &fr);  // leaves anim_ set up
        infos[ci] = anim_.clip_info();
        if (hd) {
            render_hd_frames(model, spec.frame_threads, cv, fr);
        } else if (spec.filter != Filter::Nearest || spec.scale > 1) {
            for (Image& f : fr) {
                if (!upscale_filtered(f, spec.filter, spec.scale, frame_)) return false;
                std::swap(f, frame_);
            }
        }
        total += anim_.frames();
    }
    out.frames = total;
    out.tile = make_sheet(clip_frames_);
    out.digest = image_hash(out.tile);
    if (!want_files) return true;

    const int fw = clip_frames_[0][0].width, fh = clip_frames_[0][0].height;
    if (spec.formats & (kFmtPng | kFmtStrip)) {
        out.files.push_back(OutputFile{".png", encode_png(out.tile, spec.png_level)});
        if (out.files.back().bytes.empty()) return false;
    }
    if (spec.formats & kFmtStrip) {
        SheetMeta meta;
        meta.image = std::to_string(seed) + ".png";
        meta.width = out.tile.width;
        meta.height = out.tile.height;
        std::vector<SheetClip> sc;
        for (std::size_t ci = 0; ci < nc; ++ci) {
            const ClipInfo& in = infos[ci];
            SheetClip c;
            c.name = clip_name(in.kind);
            c.from = static_cast<int>(meta.frames.size());
            c.to = c.from + in.frames - 1;
            c.row = static_cast<int>(ci);
            c.fps = in.fps;
            c.loop = in.loop;
            c.cycles = in.cycles;
            c.motion = in.loop ? anim_name(in.motion) : clip_name(in.kind);
            c.gain = in.gain;
            for (const ClipEvent& e : in.events) c.events.emplace_back(e.name, e.frame);
            const std::vector<int> ms = frame_durations_ms(in.frames, in.fps);
            for (int f = 0; f < in.frames; ++f)
                meta.frames.push_back(SheetFrame{f * fw, static_cast<int>(ci) * fh, fw, fh, ms[f]});
            sc.push_back(c);
        }
        const int scale = fh / cv.h;
        meta.pivot_x = fw / 2;
        meta.pivot_y = (cv.oy + model.height) * scale;
        meta.seed = seed;
        meta.name = out.name;
        meta.style = style_name(spec.features.style);
        meta.body = body_name(model.body);
        meta.scale = scale;
        const std::string view = !model.rig.empty() ? view_name(model.rig.view)
                                                    : (model.body == BodyPlan::Insect ? "top" : "front");
        const std::string json = aseprite_clip_json(meta, sc, view, cv.w, cv.h);
        out.files.push_back(OutputFile{".json", std::vector<uint8_t>(json.begin(), json.end())});
    }
    for (std::size_t ci = 0; ci < nc; ++ci) {
        const ClipInfo& in = infos[ci];
        const std::vector<Image>& fr = clip_frames_[ci];
        const std::string base_name = std::string("_") + clip_name(in.kind);
        if (spec.formats & kFmtGif) {
            out.files.push_back(OutputFile{base_name + ".gif", encode_gif(fr, frame_delays_cs(in.frames, in.fps))});
            if (out.files.back().bytes.empty()) return false;
        }
        if (spec.formats & kFmtApng) {
            std::vector<ApngFrame> af;
            const bool integral = in.fps == static_cast<double>(static_cast<int>(in.fps)) && in.fps >= 1 &&
                                  in.fps <= 65535;
            const std::vector<int> ms = frame_durations_ms(in.frames, in.fps);
            for (int f = 0; f < in.frames; ++f)
                af.push_back(integral ? ApngFrame{&fr[f], 1, static_cast<uint16_t>(in.fps)}
                                      : ApngFrame{&fr[f], static_cast<uint16_t>(ms[f]), 1000});
            out.files.push_back(OutputFile{base_name + ".apng", encode_apng(af, 0, spec.png_level)});
            if (out.files.back().bytes.empty()) return false;
        }
    }
    return true;
}

bool Exporter::run(uint64_t seed, const ExportSpec& spec, ExportOutput& out, bool want_files) {
    out.files.clear();
    if (!spec.clips.empty()) return run_clips(seed, spec, out, want_files);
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
    if (spec.filter == Filter::Hd) {
        // re-render at high resolution from the model (no pixel magnification)
        HdSpec hs = spec.hd;
        hs.scale = std::max(2, spec.scale);
        hd_.prepare(model, hs);
        render_hd_frames(model, spec.frame_threads, anim_.canvas(), frames_);
    } else {
        for (int f = 0; f < n; ++f) {
            anim_.pose(f, pose_);
            raster_.render(model, pose_, anim_.canvas(), frame_);
            if (!upscale_filtered(frame_, spec.filter, spec.scale, frames_[f])) return false;
        }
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
        meta.pivot_y = (cv.oy + model.height) * std::max(1, spec.scale);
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
