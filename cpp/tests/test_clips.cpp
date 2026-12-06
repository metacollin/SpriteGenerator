// Game clips (idle, walk, run, attack, hurt, jump) on the cellular-automaton
// creatures, the clip sheet export and its golden table.
#include <algorithm>
#include <cinttypes>
#include <map>
#include <string>

#include "check.hpp"
#include "gif_reader.hpp"
#include "spritegen/clips.hpp"
#include "spritegen/export.hpp"
#include "spritegen/palette.hpp"
#include "spritegen/pipeline.hpp"
#include "spritegen/render.hpp"
#include "spritegen/sheet.hpp"

using namespace spritegen;

namespace {

// A spread of CA creatures: classic, enhanced with eyes, every body plan
// with and without appendages.
Features variant(int k) {
    Features f;
    const BodyPlan plans[] = {BodyPlan::Classic, BodyPlan::Blob,   BodyPlan::Jelly,
                              BodyPlan::Beast,   BodyPlan::Insect, BodyPlan::Flyer};
    f.body = plans[k % 6];
    f.appendages = (k / 6) % 2 == 0;
    if (k % 4 != 3) {
        f.style = Style::Enhanced;
        f.eyes = EyeMode::Auto;
    }
    return f;
}

const SpriteModel& build(SpritePipeline& pipe, uint64_t seed, Features f, Params p = Params{}) {
    pipe.build(seed, p, f);
    SpriteModel& m = pipe.model();
    if (m.ramps.body.empty()) build_ramps(m, f, m.ramps);  // as the exporter does (flash colours)
    return m;
}

std::vector<ClipSpec> all_clips() {
    std::vector<ClipSpec> c;
    parse_clips("all", c);
    return c;
}

int top_row(const Image& img) {
    for (int y = 0; y < img.height; ++y)
        for (int x = 0; x < img.width; ++x)
            if (img.pixel(x, y)[3]) return y;
    return img.height;
}

int bottom_row(const Image& img) {
    for (int y = img.height - 1; y >= 0; --y)
        for (int x = 0; x < img.width; ++x)
            if (img.pixel(x, y)[3]) return y;
    return -1;
}

}  // namespace

TEST_SUITE(clips) {
    // parsing
    {
        std::vector<ClipSpec> c;
        CHECK(parse_clips("all", c) && c.size() == 6 && c[0].kind == ClipKind::Idle && c[5].kind == ClipKind::Jump,
              "parse all");
        CHECK(parse_clips("jump:9@15,idle", c) && c.size() == 2 && c[0].kind == ClipKind::Jump && c[0].frames == 9 &&
                  c[0].fps == 15 && c[1].frames == 0,
              "parse list");
        CHECK(!parse_clips("idle,idle", c) && !parse_clips("walk:0", c) && !parse_clips("swim", c) &&
                  !parse_clips("", c) && !parse_clips("run@", c),
              "parse errors");
    }

    SpritePipeline pipe;
    Animator a, b;
    Raster1x raster;
    FramePose pa, pb;
    Image ia, ib;
    const std::vector<ClipSpec> all = all_clips();
    AnimSpec base;

    // 1. the idle clip is the idle animation (same frames and fps)
    int idle_bad = 0;
    for (int k = 0; k < 12; ++k) {
        const SpriteModel& m = build(pipe, 100 + k, variant(k));
        const Canvas cv = canvas_for_clips(all, base, m.width, m.height);
        ClipSpec idle{ClipKind::Idle};
        a.setup_clip(m, idle, base, cv);
        AnimSpec as = base;
        as.style = AnimStyle::Idle;
        as.frames = 16;
        as.fps = 8;
        b.setup(m, as);
        CHECK(a.frames() == b.frames() && a.cycles() == b.cycles(), "idle clip timing differs");
        for (int f = 0; f < a.frames(); ++f) {
            a.pose(f, pa);
            b.pose(f, pb);
            raster.render(m, pa, cv, ia);
            raster.render(m, pb, cv, ib);
            idle_bad += ia.rgba != ib.rgba;
        }
    }
    CHECK(idle_bad == 0, "idle clip differs from --anim idle in %d frames", idle_bad);

    // 2. loops are periodic; one-shots are exact under refinement:
    //    frame f of F == frame 2f+1 of 2F+1
    int period_bad = 0, refine_bad = 0;
    for (int k = 0; k < 12; ++k) {
        const SpriteModel& m = build(pipe, 200 + k, variant(k));
        const Canvas cv = canvas_for_clips(all, base, m.width, m.height);
        for (const ClipSpec& c0 : all) {
            const bool loop = clip_defaults(c0.kind).loop;
            if (loop) {
                a.setup_clip(m, c0, base, cv);
                for (int f = 0; f < a.frames(); f += 3) {
                    a.pose(f, pa);
                    a.pose(f + a.frames(), pb);
                    raster.render(m, pa, cv, ia);
                    raster.render(m, pb, cv, ib);
                    period_bad += ia.rgba != ib.rgba;
                }
            } else {
                for (int F : {4, 6, 8}) {
                    ClipSpec c = c0, c2 = c0;
                    c.frames = F;
                    c2.frames = 2 * F + 1;
                    a.setup_clip(m, c, base, cv);
                    b.setup_clip(m, c2, base, cv);
                    for (int f = 0; f < F; ++f) {
                        a.pose(f, pa);
                        b.pose(2 * f + 1, pb);
                        raster.render(m, pa, cv, ia);
                        raster.render(m, pb, cv, ib);
                        refine_bad += ia.rgba != ib.rgba;
                    }
                }
            }
        }
    }
    CHECK(period_bad == 0, "loop clips not periodic in %d frames", period_bad);
    CHECK(refine_bad == 0, "one-shot frames change under refinement in %d frames", refine_bad);

    // 3. after fitting, no frame touches the canvas border; every colour is
    //    from the model palette (flash included); front views stay
    //    mirror symmetric (alpha) in the one-shots and the hop; the hit frame
    //    reaches highest, the apex frame is furthest off the ground
    int touching = 0, foreign = 0, asym = 0, frames = 0, hit_bad = 0, apex_bad = 0, flashes = 0;
    std::map<std::string, int> motions;
    for (int k = 0; k < 48; ++k) {
        const SpriteModel& m = build(pipe, 300 + k, variant(k));
        const Canvas cv = canvas_for_clips(all, base, m.width, m.height);
        std::vector<uint32_t> pal;
        m.palette(pal);
        for (const ClipSpec& c : all) {
            fit_clip(a, raster, m, c, base, cv);
            const ClipInfo& in = a.clip_info();
            ++motions[anim_name(in.motion)];
            const bool symmetric = !in.loop || in.motion == AnimStyle::Hop || in.motion == AnimStyle::Idle;
            int best_top = 1 << 30, best_bottom = 1 << 30, best_frame = -1;
            std::vector<int> tops, bottoms;
            for (int f = 0; f < a.frames(); ++f) {
                a.pose(f, pa);
                raster.render(m, pa, cv, ia);
                ++frames;
                flashes += pa.flash != 0;
                touching += touches_border(ia);
                for (int y = 0; y < ia.height; ++y)
                    for (int x = 0; x < ia.width; ++x) {
                        const uint32_t col = ia.get(x, y);
                        if (!(col >> 24)) continue;
                        foreign += !std::binary_search(pal.begin(), pal.end(), col);
                        if (symmetric) asym += ia.pixel(ia.width - 1 - x, y)[3] == 0;
                    }
                const int t = top_row(ia);
                tops.push_back(t);
                bottoms.push_back(bottom_row(ia));
                best_bottom = std::min(best_bottom, bottoms.back());
                if (t < best_top) {
                    best_top = t;
                    best_frame = f;
                }
            }
            for (const ClipEvent& e : in.events) {
                if (std::string(e.name) == "hit") hit_bad += tops[e.frame] != best_top;
                if (std::string(e.name) == "apex") apex_bad += bottoms[e.frame] != best_bottom;
            }
            (void)best_frame;
        }
    }
    CHECK(touching == 0, "%d clip frames touch the canvas border", touching);
    CHECK(foreign == 0, "%d clip pixels use colours outside the model palette", foreign);
    CHECK(asym == 0, "%d pixels break the mirror symmetry of symmetric clips", asym);
    CHECK(hit_bad == 0 && apex_bad == 0, "hit frame not the highest / apex frame not the furthest up (%d / %d)",
          hit_bad, apex_bad);
    CHECK(flashes > 0, "the hurt clip never flashes");
    CHECK(motions["walk"] > 0 && motions["hop"] > 0 && motions["flap"] > 0 && motions["wiggle"] > 0,
          "walk / hop / flap / wiggle motions not all used (%d %d %d %d)", motions["walk"], motions["hop"],
          motions["flap"], motions["wiggle"]);
    std::fprintf(stderr, "  %d clip frames checked\n", frames);

    // 4. events: walking legs touch down, jumps launch before the apex and
    //    land after it
    int events_bad = 0;
    for (int k = 0; k < 12; ++k) {
        const SpriteModel& m = build(pipe, 400 + k, variant(k));
        const Canvas cv = canvas_for_clips(all, base, m.width, m.height);
        for (const ClipSpec& c : all) {
            a.setup_clip(m, c, base, cv);
            const ClipInfo& in = a.clip_info();
            std::map<std::string, int> ev;
            for (const ClipEvent& e : in.events) {
                ev[e.name] = e.frame;
                events_bad += e.frame < 0 || e.frame >= in.frames;
            }
            if (c.kind == ClipKind::Attack) events_bad += !ev.count("hit");
            if (c.kind == ClipKind::Jump)
                events_bad += !(ev.count("launch") && ev["launch"] < ev["apex"] && ev["apex"] < ev["land"]);
            if ((c.kind == ClipKind::Walk || c.kind == ClipKind::Run) &&
                (in.motion == AnimStyle::Walk || in.motion == AnimStyle::Hop))
                events_bad += !ev.count("contact");
        }
    }
    CHECK(events_bad == 0, "%d missing or misplaced clip events", events_bad);
}

TEST_SUITE(clip_export) {
    Exporter ex;
    ExportOutput out;
    int tile_w = -1, tile_h = -1, size_bad = 0, gif_bad = 0, json_bad = 0;
    for (int k = 0; k < 12; ++k) {
        ExportSpec spec;
        spec.features = variant(k);
        spec.clips = all_clips();
        spec.clips[1].frames = 6;  // walk:6
        spec.clips[3].fps = 15;    // attack@15
        spec.formats = kFmtPng | kFmtStrip | kFmtGif | kFmtApng;
        spec.scale = 1 + k % 2;
        CHECK(!spec.classic_fast_path(), "clips must not use the classic fast path");
        CHECK(ex.run(500 + k, spec, out, true), "clip export failed");
        // the sheet: 6 rows, 16 columns (idle), the same size for every seed and body
        const int fw = out.tile.width / 16, fh = out.tile.height / 6;
        if (spec.scale == 1) {
            if (tile_w < 0) {
                tile_w = out.tile.width;
                tile_h = out.tile.height;
            }
            size_bad += out.tile.width != tile_w || out.tile.height != tile_h;
        }
        size_bad += out.tile.width % 16 != 0 || out.tile.height % 6 != 0;
        // files: png, json, then gif + apng per clip
        std::map<std::string, const OutputFile*> files;
        for (const OutputFile& f : out.files) files[f.ext] = &f;
        CHECK(out.files.size() == 2 + 2 * 6 && files.count(".png") && files.count(".json"), "clip files");
        const int frames[] = {16, 6, 6, 6, 4, 8};
        const char* names[] = {"idle", "walk", "run", "attack", "hurt", "jump"};
        for (int c = 0; c < 6; ++c) {
            const auto it = files.find(std::string("_") + names[c] + ".gif");
            if (it == files.end() || !files.count(std::string("_") + names[c] + ".apng")) {
                ++gif_bad;
                continue;
            }
            const sgtest::GifFile g = sgtest::read_gif(it->second->bytes);
            if (!g.error.empty() || static_cast<int>(g.frames.size()) != frames[c] || g.loops != 0 ||
                g.width != fw || g.height != fh) {
                ++gif_bad;
                continue;
            }
            const double fps = c == 3 ? 15 : clip_defaults(static_cast<ClipKind>(c)).fps;
            const std::vector<uint16_t> delays = frame_delays_cs(frames[c], fps);
            for (int f = 0; f < frames[c]; ++f) {
                gif_bad += g.frames[f].delay != delays[f];
                for (int y = 0; y < fh; ++y)
                    for (int x = 0; x < fw; ++x) {
                        const uint32_t want = out.tile.get(f * fw + x, c * fh + y);
                        const uint8_t i = g.frames[f].indices[static_cast<std::size_t>(y) * fw + x];
                        gif_bad += (want >> 24) < 128 ? i != 0 : (i == 0 || (g.table[i] | 0xFF000000u) != want);
                    }
            }
            // unused cells of the row stay transparent
            for (int y = 0; y < fh; ++y)
                for (int x = frames[c] * fw; x < out.tile.width; ++x) gif_bad += out.tile.pixel(x, c * fh + y)[3] != 0;
        }
        // JSON: a tag per clip with the right ranges, one-shots play once
        const std::string json(files[".json"]->bytes.begin(), files[".json"]->bytes.end());
        int from = 0;
        for (int c = 0; c < 6; ++c) {
            char tag[160];
            std::snprintf(tag, sizeof tag, "{\"name\": \"%s\", \"from\": %d, \"to\": %d, \"direction\": \"forward\"%s}",
                          names[c], from, from + frames[c] - 1, c >= 3 ? ", \"repeat\": \"1\"" : "");
            json_bad += json.find(tag) == std::string::npos;
            char fname[64];
            std::snprintf(fname, sizeof fname, "\"filename\": \"%s %d\"", names[c], frames[c] - 1);
            json_bad += json.find(fname) == std::string::npos;
            from += frames[c];
        }
        json_bad += json.find("\"version\": \"3\"") == std::string::npos;
        json_bad += json.find("{\"name\": \"hit\"") == std::string::npos;
    }
    CHECK(size_bad == 0, "clip sheets differ in size across seeds / bodies (%d)", size_bad);
    CHECK(gif_bad == 0, "per-clip GIFs differ from the sheet in %d places", gif_bad);
    CHECK(json_bad == 0, "clip JSON problems: %d", json_bad);

    // --bench digests the sheet
    ExportSpec spec;
    spec.clips = all_clips();
    ex.run(7, spec, out, false);
    CHECK(out.files.empty() && out.digest == image_hash(out.tile), "bench digest of the sheet");
}

namespace {

struct GoldenEntry {
    const char* id;
    uint64_t hash;
};

const GoldenEntry kClipGolden[] = {
#include "golden_clips.inc"
    {nullptr, 0}};

}  // namespace

// Regenerate deliberately with: spritegen_tests golden_clips --print
TEST_SUITE(golden_clips) {
    Exporter ex;
    ExportOutput out;
    std::vector<std::pair<std::string, uint64_t>> got;
    for (uint64_t s : {3ULL, 77ULL, 1234ULL})
        for (int v = 0; v < 4; ++v) {
            ExportSpec spec;
            spec.clips = all_clips();
            if (v >= 1) {
                spec.features.style = Style::Enhanced;
                spec.features.eyes = EyeMode::Auto;
            }
            if (v >= 2) {
                spec.features.body = BodyPlan::Random;
                spec.features.appendages = true;
            }
            if (v == 3) {
                spec.filter = Filter::Hd;
                spec.scale = 3;
            }
            ex.run(s, spec, out, false);
            got.push_back({"v" + std::to_string(v) + "/s" + std::to_string(s), out.digest});
        }
    if (sgtest::print_mode()) {
        for (const auto& [id, h] : got) std::printf("    {\"%s\", 0x%016" PRIx64 "ULL},\n", id.c_str(), h);
        return;
    }
    std::map<std::string, uint64_t> t;
    for (const GoldenEntry* e = kClipGolden; e->id; ++e) t[e->id] = e->hash;
    CHECK(t.size() == got.size(), "golden_clips has %zu entries, computed %zu", t.size(), got.size());
    for (const auto& [id, h] : got) {
        const auto it = t.find(id);
        CHECK(it != t.end() && it->second == h, "clip output changed: %s", id.c_str());
    }
}
