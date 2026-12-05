#include "spritegen/animation.hpp"

#include <algorithm>
#include <cmath>

#include "spritegen/detmath.hpp"

namespace spritegen {

namespace {

constexpr AnimStyle kStyles[] = {AnimStyle::None,   AnimStyle::Bob,  AnimStyle::Float,
                                 AnimStyle::Idle,   AnimStyle::Wiggle, AnimStyle::Sway,
                                 AnimStyle::Walk,   AnimStyle::Flap, AnimStyle::Auto};

}  // namespace

const char* anim_name(AnimStyle s) {
    switch (s) {
        case AnimStyle::None: return "none";
        case AnimStyle::Bob: return "bob";
        case AnimStyle::Float: return "float";
        case AnimStyle::Idle: return "idle";
        case AnimStyle::Wiggle: return "wiggle";
        case AnimStyle::Sway: return "sway";
        case AnimStyle::Walk: return "walk";
        case AnimStyle::Flap: return "flap";
        case AnimStyle::Auto: return "auto";
    }
    return "?";
}

bool parse_anim(const std::string& s, AnimStyle& out) {
    for (AnimStyle a : kStyles)
        if (s == anim_name(a)) {
            out = a;
            return true;
        }
    return false;
}

Affine2 Affine2::moved(double dx, double dy) {
    Affine2 t;
    t.tx = -dx;
    t.ty = -dy;
    return t;
}

Affine2 Affine2::scaled(double sx, double sy, double px, double py, double dx, double dy) {
    // forward: out = p + s * (src - p) + d  =>  src = p + (out - d - p) / s
    Affine2 t;
    t.a = 1.0 / sx;
    t.d = 1.0 / sy;
    t.tx = px - (px + dx) / sx;
    t.ty = py - (py + dy) / sy;
    return t;
}

void Clock::phase(int frame, double phi, int harmonic, int64_t& num, int64_t& den) const {
    const int64_t F = frames_;
    int64_t steps = (static_cast<int64_t>(harmonic) * cycles_ % F) * (frame % F) % F;
    if (steps < 0) steps += F;
    int64_t phiq = std::llround(phi * kQuantum) % kQuantum;
    if (phiq < 0) phiq += kQuantum;
    den = F * kQuantum;
    num = steps * kQuantum + phiq * F;
}

double Clock::sin(int frame, double phi, int harmonic) const {
    int64_t n, d;
    phase(frame, phi, harmonic, n, d);
    return detmath::sin_ratio(n, d);
}

double Clock::cos(int frame, double phi, int harmonic) const {
    int64_t n, d;
    phase(frame, phi, harmonic, n, d);
    return detmath::cos_ratio(n, d);
}

double Clock::turns(int frame, double phi, int harmonic) const {
    int64_t n, d;
    phase(frame, phi, harmonic, n, d);
    return static_cast<double>(n % d) / static_cast<double>(d);
}

int classic_bob_offset(int lifetime, int frame, int frames, float amplitude) {
    const double phase = frames > 0 ? 6.283185307179586 * frame / frames : 0.0;
    return static_cast<int>(std::lround(std::sin(lifetime + phase) * amplitude));
}

int Animator::default_frames(AnimStyle s) {
    switch (s) {
        case AnimStyle::None: return 1;
        case AnimStyle::Bob: return 12;
        case AnimStyle::Walk: return 12;
        case AnimStyle::Flap: return 8;
        default: return 24;
    }
}

double Animator::natural_hz(AnimStyle s) {
    switch (s) {
        case AnimStyle::Float: return 0.5;
        case AnimStyle::Idle: return 0.35;
        case AnimStyle::Wiggle: return 0.6;
        case AnimStyle::Sway: return 0.5;
        case AnimStyle::Walk: return 1.0;
        case AnimStyle::Flap: return 2.0;
        default: return 0.5;
    }
}

Canvas Animator::canvas_for(const AnimSpec& spec, int width, int height) {
    Canvas c;
    int mx = 0, my = 0;
    const int amp = static_cast<int>(std::ceil(std::max(0.0f, spec.amplitude)));
    switch (spec.style) {
        case AnimStyle::None: break;
        case AnimStyle::Bob:
        case AnimStyle::Float: my = amp; break;
        default: my = amp + 2; mx = 1; break;
    }
    c.w = width + 2 + 2 * mx;
    c.h = height + 2 + 2 * my;
    c.ox = 1 + mx;
    c.oy = 1 + my;
    return c;
}

void Animator::setup(const SpriteModel& model, const AnimSpec& spec) {
    model_ = &model;
    spec_ = spec;
    frames_ = spec.frames > 0 ? spec.frames : default_frames(spec.style);
    if (spec.style == AnimStyle::None) frames_ = 1;
    int cycles = spec.cycles;
    if (cycles <= 0) {
        if (spec.style == AnimStyle::Bob) {
            cycles = 1;  // classic: one full cycle per loop
        } else {
            const double seconds = frames_ / (spec.fps > 0 ? spec.fps : 12.0);
            cycles = std::max(1, static_cast<int>(std::lround(natural_hz(spec.style) * seconds)));
        }
    }
    clock_ = Clock(frames_, cycles);
    canvas_ = canvas_for(spec, model.width, model.height);
}

void Animator::pose(int frame, FramePose& out) const {
    const SpriteModel& m = *model_;
    out.parts.assign(m.parts.size(), PartPose{});
    switch (spec_.style) {
        case AnimStyle::Bob:
            // the original: every part bobs with its own phase
            for (std::size_t i = 0; i < m.parts.size(); ++i)
                out.parts[i].inv =
                    Affine2::moved(0, classic_bob_offset(m.parts[i].lifetime, frame, frames_, spec_.amplitude));
            break;
        case AnimStyle::Float:
        default: {
            // smooth bob: body parts float with their classic phase; holes
            // (eyes, cavities) stay with the body part around them
            for (std::size_t i = 0; i < m.parts.size(); ++i) {
                const Part& p = m.parts[i];
                if (p.kind == PartKind::Hole) continue;
                const double phi = p.lifetime / detmath::kTau;
                out.parts[i].inv = Affine2::moved(0, spec_.amplitude * clock_.sin(frame, phi));
            }
            for (std::size_t i = 0; i < m.parts.size(); ++i) {
                const Part& p = m.parts[i];
                if (p.kind == PartKind::Hole && p.parent >= 0) out.parts[i].inv = out.parts[p.parent].inv;
            }
            break;
        }
        case AnimStyle::None: break;
    }
}

}  // namespace spritegen
