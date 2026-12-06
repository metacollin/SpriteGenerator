// Game animation clips: idle, walk, run (loops) and attack, hurt, jump
// (one-shots), exported together as the rows of one sprite sheet.
//
// One-shot clips are driven by timelines of semantic channels (Controls)
// sampled at tau_f = (f + 1) / (F + 1): a clip never shows the rest pose
// itself, every channel is 0 at tau = 0 and tau = 1, and frame 2f+1 of a
// (2F+1)-frame clip equals frame f of an F-frame clip.
#pragma once

#include <string>
#include <vector>

#include "spritegen/animation.hpp"

namespace spritegen {

class Raster1x;

const char* clip_name(ClipKind k);
bool parse_clip_kind(const std::string& s, ClipKind& out);
// "all" or a comma list of name[:frames][@fps], e.g. "idle:16@8,walk,attack@15".
bool parse_clips(const std::string& s, std::vector<ClipSpec>& out);

struct ClipDefaults {
    int frames;
    double fps;
    bool loop;
};
ClipDefaults clip_defaults(ClipKind k);

// Semantic channels of a one-shot frame (all 0 at rest).
struct Controls {
    double crouch = 0;    // 0..1 knees bend (anticipation, landing)
    double lift = 0;      // 0..1 of the clip's jump height
    double squash = 0;    // + wider and shorter, - narrower and taller (about the feet)
    double reach = 0;     // -1 wind-up .. +1 full extension of the attacking limb
    double lunge = 0;     // -1 .. +1 the body follows the strike
    double jaw = 0;       // 0..1 mouth open
    double tuck = 0;      // 0..1 legs pulled up in the air
    double recoil = 0;    // hurt: 1 = knocked back
    double shake = 0;     // hurt: -1 .. 1 jitter
    double eye_closure = 0;
    int flash = 0;        // 0 none, 1 white, 2 tint
};

// The one-shot timelines.
Controls clip_controls(ClipKind kind, double tau);

// Canvas margins (cells) a clip needs around a W x H sprite with motion
// amplitude `amp`; the canvas of a clip set is the maximum over its clips.
struct ClipMargins {
    int mx = 1, top = 1, bot = 1;
};
ClipMargins clip_margins(ClipKind k, int width, int height, float amp);
// The 1x canvas shared by all clips of a set: depends only on the clip set,
// the amplitude and the sprite size (never on the seed or the body).
Canvas canvas_for_clips(const std::vector<ClipSpec>& clips, const AnimSpec& base, int width, int height);

// Sets up a clip and lowers its motion (gain 1, .85, .7, .55, .4) until no
// frame drawn at 1x touches the canvas border. Returns the gain used; with
// `frames`, also the 1x frames of that gain.
double fit_clip(Animator& anim, Raster1x& raster, const SpriteModel& m, const ClipSpec& clip, const AnimSpec& base,
                const Canvas& canvas, std::vector<Image>* frames = nullptr);

// True when an opaque pixel lies on the outermost rows / columns.
bool touches_border(const Image& img);

}  // namespace spritegen
