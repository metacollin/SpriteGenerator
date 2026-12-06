#include "cli_options.hpp"

#include "spritegen/clips.hpp"
#include "spritegen/hd.hpp"

#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <random>
#include <thread>

using namespace spritegen;

void print_usage(FILE* f) {
    std::fprintf(f,
R"(usage: spritegen [options]

Procedural pixel-art sprite generator (C++ port of the Godot SpriteGenerator).
A seed produces the same sprite and name as the original Godot version.

Sprite:
  -W, --width N         sprite width in cells (default 45)
  -H, --height N        sprite height in cells (default 45)
  -c, --colors N        palette size (default 12)
      --no-outline      disable the black outline
Seeds:
  -s, --seed S          first seed; sprites use S, S+1, ... (default: random)
  -n, --count N         number of sprites (default 1)
      --seeds a,b,c     explicit list of seeds (overrides --seed/--count)
Look:
      --style S         classic | enhanced (default classic). enhanced relights the
                        sprite with rounded volumes and perceptual palettes
                        (automaton creatures; skeleton creatures always use
                        the original colouring)
      --outline-style S black | selective (default: black for classic,
                        selective for enhanced: coloured, lighter where lit)
      --light L         top-left | top (default top-left)
      --markings M      none | auto | belly | spots | stripes (enhanced style and
                        skeleton creatures; default auto)
      --dither          ordered dithering between shades (enhanced)
      --ramp N          shades per body ramp, 3-16 (enhanced; default 7)
      --eyes E          classic | auto | none (default classic). auto turns eye-like
                        holes into real eyes (or carves eye sockets) that can blink
                        (automaton creatures; skeleton creatures have none)
Anatomy:
      --body PLAN       classic | blob | jelly | beast | insect | flyer | random
                        (default classic): steer the automaton toward a body layout;
                        humanoid | quadruped | serpent | fish | bird | plant |
                        spider: a skeleton creature, fleshed out and coloured like
                        the original (sprites of at least 20x20 cells); freeform:
                        a creature grown by a cellular automaton and rigged from
                        its shape (any number of legs and tendrils, IK walking);
                        rig: one of them at random; any: a random body plan or
                        skeleton creature
      --view V          skeleton creatures: auto | side | front | top (default auto:
                        the creature's natural view; freeform: one per seed)
      --texture T       skeleton creatures: organic | clean (default organic: a
                        lumpy, uneven outline that moves with the bones)
      --appendages A    none | auto (default none): rigged legs, antennae, horns
                        and tentacles that walk / wave in the animations
Presets (explicit options override them):
      --preset P        classic: the original look
                        remaster: the original colouring with selective
                        outlines, idle animation, MMPX 4x, GIF
                        creature: remaster + random body plan, appendages and
                        the matching animation (walk, flap, wiggle)
                        hd: remaster rendered with --filter hd at 8x, APNG
                        game: random skeleton creatures with all game clips:
                        sheet + Aseprite JSON + one GIF per clip, 1x
                        game-hd: game with --filter hd -x 4, plus APNG
Animation:
      --anim STYLE      none | bob | float | idle | wiggle | walk | flap | hop | auto
                        (default: none; bob if -f > 1)
                        idle: breathing, floating parts, blinking/glancing eyes
                        wiggle: jelly-like travelling wave
                        walk: legs step (front view) or a tripod gait (insects)
                        flap: wings beat (flyers)
                        hop: hops in place
                        auto: what suits the body plan
      --no-blink, --no-glance   disable those parts of the idle animation
      --clips LIST      game clips: all, or a comma list of idle, walk, run,
                        attack, hurt, jump, each optionally name:FRAMES@FPS
                        (defaults idle:16@8 walk:8@10 run:6@12 attack:6@12
                        hurt:4@10 jump:8@12; -f / --fps set the rest). Output:
                        one sheet (a row per clip), strip: Aseprite JSON with
                        a frame tag per clip, gif/apng: <seed>_<clip>.gif/.apng
  -f, --frames N        frames per loop (default per style; -f N alone = classic bob)
      --fps F           frames per second for GIF/APNG/JSON timing (default 12)
      --cycles N        motion cycles per loop (default: from the style's speed)
  -a, --amplitude PX    bob / float amplitude in pixels (default 2)
Output:
  -o, --out DIR         output directory (default "sprites")
      --format LIST     comma list of png, strip, gif, apng (default png)
                        png: still, or all frames side by side when animated
                        strip: the png plus <seed>.json (Aseprite format)
  -x, --scale N         integer magnification (default 1)
      --filter F        magnification: nearest | epx | scale3x | mmpx | hd
                        (default nearest). hd redraws the sprite at -x times the
                        resolution from smooth distance fields (round outlines,
                        sub-pixel smooth motion), using the sprite's own colours
      --hd-color C      hd colours: auto | vote | shade | cells (default auto)
      --hd-outline W    hd outline width in cells (default 1)
      --aa              hd: anti-aliased (semi-transparent) silhouette edge
      --sheet COLS      pack all sprites into DIR/sheet.png with COLS columns
      --png-level L     zlib level 0-9 (default 6)
Performance:
  -j, --threads N       worker threads (default: all hardware threads)
      --bench           generate and render only (no files); print throughput
  -q, --quiet           do not print names
  -h, --help

Files: DIR/<seed>.png|.json|.gif|.apng (clips: DIR/<seed>_<clip>.gif|.apng; or
DIR/sheet.png) plus DIR/manifest.tsv.
)");
}

[[noreturn]] void die(const std::string& msg) {
    std::fprintf(stderr, "spritegen: %s\n", msg.c_str());
    std::exit(2);
}

namespace {

bool parse_u64(const char* s, uint64_t& out) {
    char* end = nullptr;
    errno = 0;
    const unsigned long long v = std::strtoull(s, &end, 0);
    if (errno || end == s || *end) return false;
    out = v;
    return true;
}

bool parse_int(const char* s, long long lo, long long hi, long long& out) {
    char* end = nullptr;
    errno = 0;
    const long long v = std::strtoll(s, &end, 0);
    if (errno || end == s || *end || v < lo || v > hi) return false;
    out = v;
    return true;
}

bool parse_double(const char* s, double lo, double hi, double& out) {
    char* end = nullptr;
    errno = 0;
    const double v = std::strtod(s, &end);
    if (errno || end == s || *end || !(v >= lo && v <= hi)) return false;
    out = v;
    return true;
}

}  // namespace

namespace {

void apply_preset(const std::string& name, ExportSpec& sp) {
    if (name == "classic") {
        sp = ExportSpec{};
    } else if (name == "hd") {
        apply_preset("remaster", sp);
        sp.filter = Filter::Hd;
        sp.scale = 8;
        sp.formats = kFmtApng;
    } else if (name == "creature") {
        apply_preset("remaster", sp);
        sp.features.body = BodyPlan::Random;
        sp.features.appendages = true;
        sp.anim.style = AnimStyle::Auto;
    } else if (name == "game") {
        // skeleton creatures with every game clip: sheet, JSON tags, GIFs
        sp = ExportSpec{};
        sp.features.outline = OutlineStyle::Selective;
        sp.features.body = BodyPlan::Rig;
        parse_clips("all", sp.clips);
        sp.formats = kFmtPng | kFmtStrip | kFmtGif;
    } else if (name == "game-hd") {
        apply_preset("game", sp);
        sp.filter = Filter::Hd;
        sp.scale = 4;
        sp.formats |= kFmtApng;
    } else if (name == "remaster") {
        // the original colouring, coloured outlines, idle motion, smooth upscale
        sp.features.outline = OutlineStyle::Selective;
        sp.anim.style = AnimStyle::Idle;
        sp.filter = Filter::Mmpx;
        sp.scale = 4;
        sp.formats = kFmtGif;
    } else {
        die("unknown preset: " + name);
    }
}

}  // namespace

CliOptions parse_cli(int argc, char** argv) {
    CliOptions o;
    ExportSpec& sp = o.spec;
    // presets first, so explicit options override them
    for (int i = 1; i + 1 < argc; ++i)
        if (std::string(argv[i]) == "--preset") apply_preset(argv[i + 1], sp);
    uint64_t seed = 0;
    bool seed_given = false;
    long long count = 1;
    bool anim_given = false, frames_given = false, fps_given = false, clips_given = false;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto val = [&]() -> const char* {
            if (i + 1 >= argc) die("missing value for " + a);
            return argv[++i];
        };
        auto num = [&](long long lo, long long hi) {
            long long v;
            const char* s = val();
            if (!parse_int(s, lo, hi, v)) die("invalid value for " + a + ": " + s);
            return v;
        };
        auto real = [&](double lo, double hi) {
            double v;
            const char* s = val();
            if (!parse_double(s, lo, hi, v)) die("invalid value for " + a + ": " + s);
            return v;
        };
        if (a == "-h" || a == "--help") {
            print_usage(stdout);
            std::exit(0);
        } else if (a == "-W" || a == "--width") {
            sp.params.width = static_cast<int>(num(1, 4096));
        } else if (a == "-H" || a == "--height") {
            sp.params.height = static_cast<int>(num(1, 4096));
        } else if (a == "-c" || a == "--colors") {
            sp.params.colors = static_cast<int>(num(2, 256));
        } else if (a == "--no-outline") {
            sp.params.outline = false;
        } else if (a == "-s" || a == "--seed") {
            const char* s = val();
            if (!parse_u64(s, seed)) die(std::string("invalid seed: ") + s);
            seed_given = true;
        } else if (a == "-n" || a == "--count") {
            count = num(1, 1LL << 40);
        } else if (a == "--seeds") {
            std::string list = val();
            std::size_t pos = 0;
            while (pos <= list.size()) {
                const std::size_t comma = list.find(',', pos);
                const std::string item =
                    list.substr(pos, comma == std::string::npos ? std::string::npos : comma - pos);
                uint64_t v;
                if (!parse_u64(item.c_str(), v)) die("invalid seed in --seeds: " + item);
                o.seeds.push_back(v);
                if (comma == std::string::npos) break;
                pos = comma + 1;
            }
        } else if (a == "-o" || a == "--out") {
            o.out_dir = val();
        } else if (a == "-x" || a == "--scale") {
            sp.scale = static_cast<int>(num(1, 64));
        } else if (a == "-f" || a == "--frames") {
            sp.anim.frames = static_cast<int>(num(1, 1024));
            frames_given = true;
        } else if (a == "-a" || a == "--amplitude") {
            sp.anim.amplitude = static_cast<float>(real(0, 1000));
        } else if (a == "--preset") {
            val();  // applied above
        } else if (a == "--style") {
            const std::string s = val();
            if (!parse_style(s, sp.features.style)) die("unknown style: " + s);
        } else if (a == "--outline-style") {
            const std::string s = val();
            if (!parse_outline(s, sp.features.outline)) die("unknown outline style: " + s);
        } else if (a == "--light") {
            const std::string s = val();
            if (!parse_light(s, sp.features.light)) die("unknown light: " + s);
        } else if (a == "--markings") {
            const std::string s = val();
            if (!parse_markings(s, sp.features.markings)) die("unknown markings: " + s);
        } else if (a == "--eyes") {
            const std::string s = val();
            if (!parse_eyes(s, sp.features.eyes)) die("unknown eye mode: " + s);
        } else if (a == "--appendages") {
            const std::string s = val();
            if (s == "auto")
                sp.features.appendages = true;
            else if (s == "none")
                sp.features.appendages = false;
            else
                die("unknown --appendages value: " + s);
        } else if (a == "--body") {
            const std::string s = val();
            if (!parse_body(s, sp.features.body)) die("unknown body plan: " + s);
        } else if (a == "--view") {
            const std::string s = val();
            if (!parse_view(s, sp.features.view)) die("unknown view: " + s);
        } else if (a == "--texture") {
            const std::string s = val();
            if (!parse_texture(s, sp.features.texture)) die("unknown texture: " + s);
        } else if (a == "--no-blink") {
            sp.anim.blink = false;
        } else if (a == "--no-glance") {
            sp.anim.glance = false;
        } else if (a == "--dither") {
            sp.features.dither = true;
        } else if (a == "--ramp") {
            sp.features.ramp = static_cast<int>(num(3, 16));
        } else if (a == "--anim") {
            const std::string s = val();
            if (!parse_anim(s, sp.anim.style)) die("unknown animation style: " + s);
            anim_given = true;
            if (sp.anim.style == AnimStyle::Sway)
                die("animation style '" + s + "' is not available yet");
        } else if (a == "--fps") {
            sp.anim.fps = real(0.1, 1000);
            fps_given = true;
        } else if (a == "--clips") {
            const std::string s = val();
            if (!parse_clips(s, sp.clips)) die("invalid --clips list: " + s);
            clips_given = true;
        } else if (a == "--cycles") {
            sp.anim.cycles = static_cast<int>(num(1, 1000));
        } else if (a == "--format") {
            const std::string s = val();
            if (!parse_formats(s, sp.formats)) die("invalid --format list: " + s);
        } else if (a == "--filter") {
            const std::string s = val();
            if (!parse_filter(s, sp.filter)) die("unknown filter: " + s);

        } else if (a == "--hd-color") {
            const char* s = val();
            if (!parse_hd_color(s, sp.hd.color)) die(std::string("unknown --hd-color: ") + s);
        } else if (a == "--hd-outline") {
            sp.hd.outline = static_cast<float>(real(0.0, 4.0));
        } else if (a == "--aa") {
            sp.hd.aa = true;
        } else if (a == "--sheet") {
            o.sheet_cols = static_cast<int>(num(1, 1 << 16));
        } else if (a == "--png-level") {
            sp.png_level = static_cast<int>(num(0, 9));
        } else if (a == "-j" || a == "--threads") {
            o.threads = static_cast<unsigned>(num(1, 4096));
        } else if (a == "--bench") {
            o.bench = true;
        } else if (a == "-q" || a == "--quiet") {
            o.quiet = true;
        } else {
            print_usage(stderr);
            die("unknown option " + a);
        }
    }
    if (o.seeds.empty()) {
        if (!seed_given) {
            std::random_device rd;
            seed = (static_cast<uint64_t>(rd()) << 32 | rd()) & 0xFFFFFFFFu;  // like randi()
        }
        o.seeds.resize(static_cast<std::size_t>(count));
        for (long long i = 0; i < count; ++i) o.seeds[i] = seed + static_cast<uint64_t>(i);
    }
    if (anim_given && !clips_given) sp.clips.clear();  // an explicit --anim replaces a preset's clips
    if (!sp.clips.empty()) {
        if (anim_given) die("--clips and --anim cannot be combined");
        for (ClipSpec& c : sp.clips) {
            if (c.frames == 0 && frames_given) c.frames = sp.anim.frames;
            if (c.fps == 0 && fps_given) c.fps = sp.anim.fps;
        }
    }
    if (o.sheet_cols > 0 && (sp.formats & ~static_cast<uint32_t>(kFmtPng)))
        die("--sheet writes a single PNG; it cannot be combined with --format " +
            std::string("strip/gif/apng"));
    if (o.threads == 0) o.threads = std::max(1u, std::thread::hardware_concurrency());
    // few sprites, many threads: render their frames in parallel instead
    if (o.seeds.size() < o.threads)
        sp.frame_threads = static_cast<int>(o.threads / std::max<std::size_t>(1, o.seeds.size()));
    o.threads = static_cast<unsigned>(std::min<std::size_t>(o.threads, o.seeds.size()));
    return o;
}
