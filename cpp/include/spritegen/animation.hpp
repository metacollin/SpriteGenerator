// Animation: turns a SpriteModel into a sequence of poses.
//
// Time is exact: a loop of F frames contains a whole number of motion cycles
// and every phase is an exact fraction of a turn (Clock), so loops are
// seamless and the frame f of an F-frame loop equals frame m*f of an
// m*F-frame loop bit for bit - in-between frames are exact.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "spritegen/eyes.hpp"
#include "spritegen/features.hpp"
#include "spritegen/model.hpp"

namespace spritegen {

const char* anim_name(AnimStyle s);
bool parse_anim(const std::string& s, AnimStyle& out);

struct AnimSpec {
    AnimStyle style = AnimStyle::None;
    int frames = 0;          // 0: the style's default
    double fps = 12;
    float amplitude = 2.0f;  // pixels (bob, float)
    int cycles = 0;          // motion cycles per loop; 0: from the style's natural speed
    bool blink = true;
    bool glance = true;
};

// Maps an output position to a source position. x is measured from the
// sprite's mirror axis (u = x - (width - 1) / 2) so that mirror-symmetric
// motion produces exactly mirrored coordinates:
//   source_u = a * u + b * y + tx,   source_y = c * u + d * y + ty
struct Affine2 {
    double a = 1, b = 0, c = 0, d = 1, tx = 0, ty = 0;
    double u(double pu, double py) const { return a * pu + b * py + tx; }
    double y(double pu, double py) const { return c * pu + d * py + ty; }
    bool linear_identity() const { return a == 1 && b == 0 && c == 0 && d == 1; }
    // inverse map of "move by (dx, dy)"
    static Affine2 moved(double dx, double dy);
    // inverse map of "scale by (sx, sy) about (pu, py), then move by (dx, dy)";
    // pu is relative to the mirror axis
    static Affine2 scaled(double sx, double sy, double pu, double py, double dx = 0, double dy = 0);
};

// A smooth displacement field (organic motion), evaluated at source
// positions: the renderer finds the source point that the field moves onto
// each output cell. u is measured from the mirror axis.
struct FieldDesc {
    enum Kind : uint8_t { None, Wiggle, Flap } kind = None;
    double amp = 0;     // cells
    double wave = 0;    // turns per cell along y
    double phase = 0;   // turns
    double cy = 0, rx = 1, ry = 1;  // wiggle: falloff ellipse (centred on the axis)
    double shoulder = 0, span = 1;  // flap: wing root distance from the axis and wing span
    void displacement(double u, double y, double& du, double& dy) const;
    double max_displacement() const { return amp * 1.2; }
};

struct PartPose {
    bool visible = true;
    Affine2 inv;     // output -> source
    int field = -1;  // index into FramePose::fields, applied after `inv`
};

struct FramePose {
    std::vector<PartPose> parts;  // one per model part
    std::vector<EyeState> eyes;   // one per model eye (empty: all open, looking ahead)
    std::vector<FieldDesc> fields;
    std::vector<ChainPose> chains;  // one per model chain
    int flash = 0;  // hurt flash of every fill pixel: 0 none, 1 white, 2 accent tint (outlines kept)
    RigPose rig;    // skeleton creatures: the skeleton's pose (world transforms filled)
};

// --- game clips (clips.hpp: names, defaults, timelines, canvas) ----------------

enum class ClipKind : uint8_t { Idle, Walk, Run, Attack, Hurt, Jump };
constexpr int kClipKinds = 6;

struct ClipSpec {
    ClipKind kind = ClipKind::Idle;
    int frames = 0;  // 0: the clip's default
    double fps = 0;  // 0: the clip's default
    int cycles = 0;  // loops: motion cycles per loop (0: from the motion's natural speed)
};

struct ClipEvent {
    const char* name = "";  // contact, hit, launch, apex, land
    int frame = 0;
};

struct ClipInfo {
    ClipKind kind = ClipKind::Idle;
    int frames = 1;
    double fps = 12;
    int cycles = 1;                      // loops: motion cycles per loop
    bool loop = true;                    // idle, walk, run loop; attack, hurt, jump play once
    AnimStyle motion = AnimStyle::Idle;  // what moves the clip (loops: idle / walk / flap / wiggle / hop)
    double gain = 1;                     // spatial amplitude after fitting the canvas
    std::vector<ClipEvent> events;
};

// Model cell (0, 0) is drawn at canvas pixel (ox, oy).
struct Canvas {
    int w = 0, h = 0;
    int ox = 1, oy = 1;
};

// Exact periodic time. A component with phase offset phi (turns; quantized to
// 1/kQuantum) moving `harmonic` times as fast as the base motion has, at frame
// f, the phase harmonic*cycles*f/frames + phi turns, kept as an exact fraction.
class Clock {
public:
    static constexpr int64_t kQuantum = 3600;
    Clock() = default;
    Clock(int frames, int cycles) : frames_(frames < 1 ? 1 : frames), cycles_(cycles) {}
    void phase(int frame, double phi, int harmonic, int64_t& num, int64_t& den) const;
    double sin(int frame, double phi = 0, int harmonic = 1) const;
    double cos(int frame, double phi = 0, int harmonic = 1) const;
    // fractional position in the loop (turns of the base motion), exact
    double turns(int frame, double phi = 0, int harmonic = 1) const;
    int frames() const { return frames_; }
    int cycles() const { return cycles_; }

private:
    int frames_ = 1, cycles_ = 1;
};

class Animator {
public:
    // The model must outlive the animator's use of it.
    void setup(const SpriteModel& model, const AnimSpec& spec);
    int frames() const { return frames_; }
    int cycles() const { return clock_.cycles(); }
    const Canvas& canvas() const { return canvas_; }
    const AnimSpec& spec() const { return spec_; }
    void pose(int frame, FramePose& out) const;

    static int default_frames(AnimStyle s);
    static double natural_hz(AnimStyle s);
    // Canvas for a style; depends only on the options and sprite size.
    static Canvas canvas_for(const AnimSpec& spec, int width, int height);

    // eye state at a frame (blinks and glances of the idle style)
    EyeState eye_state(int frame) const;
    AnimStyle style() const { return spec_.style; }

    // A game clip on a canvas shared by all clips of a set (canvas_for_clips).
    // `base` gives the amplitude and the blink / glance switches; `gain`
    // scales the motion (fit_clip lowers it until no frame touches the
    // canvas border). Loops reuse the styles above (run: faster and larger);
    // one-shots follow the timelines of clips.hpp.
    void setup_clip(const SpriteModel& model, const ClipSpec& clip, const AnimSpec& base, const Canvas& canvas,
                    double gain = 1.0);
    bool clip_mode() const { return clip_mode_; }
    const ClipInfo& clip_info() const { return clip_; }

private:
    void pose_chains(int frame, FramePose& out) const;
    void setup_style(const SpriteModel& model, const AnimSpec& spec);
    void pose_rig(int frame, FramePose& out) const;
    void pose_oneshot(int frame, FramePose& out) const;
    void pose_chain_oneshot(const SpriteModel& m, const ChainDesc& c, int frame, double hip_u, double hip_y,
                            ChainPose& cp) const;
    // whole-body motion of a one-shot at tau: scale (sx, sy) about the feet, then move up by -dy
    void oneshot_body(double tau, double& sx, double& sy, double& dy) const;
    double oneshot_tau(int frame) const { return static_cast<double>(frame % frames_ + 1) / (frames_ + 1); }
    struct Glance {
        int start;
        float gx, gy;
    };
    const SpriteModel* model_ = nullptr;
    AnimSpec spec_;
    int frames_ = 1;
    Clock clock_;
    Canvas canvas_;
    std::vector<int> blinks_;     // blink centre frames
    double blink_half_ = 1.5;     // blink half width in frames
    std::vector<Glance> glances_;  // gaze segments, sorted by start frame
    int glance_blend_ = 1;        // frames to move the eyes between targets
    double gain_ = 1.0;           // motion amplitude factor (clips: run, fitting)
    double ground_ = 0;           // y of the ground line under the rest sprite
    bool clip_mode_ = false;
    ClipInfo clip_;
};

// The original Godot bob offset: round(sin(lifetime + 2*pi*frame/frames) * A).
int classic_bob_offset(int lifetime, int frame, int frames, float amplitude);

}  // namespace spritegen
