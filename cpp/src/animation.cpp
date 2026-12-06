#include "spritegen/animation.hpp"

#include <algorithm>
#include <cmath>

#include "spritegen/detmath.hpp"
#include "spritegen/rng.hpp"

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

Affine2 Affine2::scaled(double sx, double sy, double pu, double py, double dx, double dy) {
    // forward: out = p + s * (src - p) + d  =>  src = p + (out - d - p) / s
    Affine2 t;
    t.a = 1.0 / sx;
    t.d = 1.0 / sy;
    t.tx = pu == 0 && dx == 0 ? 0.0 : pu - (pu + dx) / sx;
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

void FieldDesc::displacement(double u, double y, double& du, double& dy) const {
    du = dy = 0;
    if (kind != Wiggle) return;
    const double a = u / rx, b = (y - cy) / ry;
    const double w = detmath::smoothstep(0.35, 1.0, std::sqrt(a * a + b * b));
    if (w == 0) return;
    const double t = phase - wave * y;
    du = amp * w * detmath::sin_turns(t) * std::clamp(u * 0.5, -1.0, 1.0);  // antisymmetric in u
    dy = 0.5 * amp * w * detmath::sin_turns(t + 0.25);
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

void Animator::setup(const SpriteModel& model, const AnimSpec& spec_in) {
    model_ = &model;
    AnimSpec spec = spec_in;
    if (spec.style == AnimStyle::Auto) {
        spec.style = model.natural_anim;
        // styles of later milestones fall back to idle
        if (spec.style != AnimStyle::Idle && spec.style != AnimStyle::Wiggle) spec.style = AnimStyle::Idle;
    }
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

    // idle: blinks and glances, from their own random stream
    blinks_.clear();
    glances_.clear();
    const bool lively = spec.style == AnimStyle::Idle || spec.style == AnimStyle::Wiggle ||
                        spec.style == AnimStyle::Walk || spec.style == AnimStyle::Flap;
    if (lively && !model.eyes.empty()) {
        const double fps = spec.fps > 0 ? spec.fps : 12.0;
        const double seconds = frames_ / fps;
        FeatureRng rng(model.seed, salt("anim"));
        if (spec.blink && frames_ >= 4) {
            FeatureRng rb = rng.fork(1);
            const int n = seconds >= 1.5 ? std::max(1, static_cast<int>(seconds / 3.5)) : 0;
            for (int i = 0; i < n; ++i) {
                const int c = static_cast<int>(frames_ * ((i + 0.25 + 0.5 * rb.uniform()) / n)) % frames_;
                blinks_.push_back(c);
                if (rb.chance(0.15))
                    blinks_.push_back((c + std::max(2, static_cast<int>(std::lround(0.25 * fps)))) % frames_);
            }
            blink_half_ = std::max(1.5, 0.12 * fps);
        }
        if (spec.glance && frames_ >= 6) {
            FeatureRng rg = rng.fork(2);
            const int segments = 2 + rg.below(2);
            float px = 9, py = 9;
            for (int j = 0; j < segments; ++j) {
                const int start = static_cast<int>(frames_ * ((j + 0.3 * rg.uniform()) / segments));
                float gx = 0, gy = 0;
                for (int tries = 0; tries < 4; ++tries) {
                    const double u = rg.uniform();
                    gx = u < 0.5 ? 0.0f : (u < 0.7 ? -0.8f : (u < 0.9 ? 0.8f : 0.0f));
                    gy = u >= 0.9 ? -0.7f : 0.0f;
                    if (gx != px || gy != py) break;
                }
                glances_.push_back(Glance{start, gx, gy});
                px = gx;
                py = gy;
            }
            glance_blend_ = std::max(1, static_cast<int>(std::lround(0.08 * fps)));
        }
    }
}

EyeState Animator::eye_state(int frame) const {
    EyeState st;
    const int F = frames_;
    frame %= F;
    for (int c : blinks_) {
        int d = std::abs(frame - c);
        d = std::min(d, F - d);
        st.closure = std::max(st.closure, static_cast<float>(std::clamp(1.0 - d / blink_half_, 0.0, 1.0)));
    }
    if (!glances_.empty()) {
        // the segment containing `frame` (cyclic) and the one before it
        int cur = static_cast<int>(glances_.size()) - 1;
        for (int j = 0; j < static_cast<int>(glances_.size()); ++j)
            if (glances_[j].start <= frame) cur = j;
        const Glance& g = glances_[cur];
        const Glance& prev = glances_[(cur + glances_.size() - 1) % glances_.size()];
        int since = frame - g.start;
        if (since < 0) since += F;
        double t = since >= glance_blend_ ? 1.0 : detmath::smoothstep(0, glance_blend_ + 1.0, since + 1.0);
        st.gx = static_cast<float>(prev.gx + (g.gx - prev.gx) * t);
        st.gy = static_cast<float>(prev.gy + (g.gy - prev.gy) * t);
    }
    return st;
}

void Animator::pose(int frame, FramePose& out) const {
    const SpriteModel& m = *model_;
    out.parts.assign(m.parts.size(), PartPose{});
    out.eyes.assign(m.eyes.size(), EyeState{});
    out.fields.clear();
    switch (spec_.style) {
        case AnimStyle::Idle: {
            // breathing: the main body squashes and stretches about its feet
            const double breath = clock_.sin(frame);
            for (std::size_t i = 0; i < m.parts.size(); ++i) {
                const Part& p = m.parts[i];
                if (p.kind == PartKind::Hole) continue;
                const bool body = static_cast<int>(i) == m.main_body || (m.main_body >= 0 && p.twin == m.main_body);
                if (body) {
                    // the main body (and its mirror twin) breathe about the mirror axis
                    const Part& mb = m.parts[m.main_body];
                    const double a = std::min(0.045, 2.0 / std::max(1, mb.box.h()));
                    out.parts[i].inv = Affine2::scaled(1 - 0.5 * a * breath, 1 + a * breath, 0.0, mb.box.y1 + 0.5);
                } else {
                    const double phi = p.lifetime / detmath::kTau;
                    out.parts[i].inv = Affine2::moved(0, 0.5 * spec_.amplitude * clock_.sin(frame, phi));
                }
            }
            for (std::size_t i = 0; i < m.parts.size(); ++i) {
                const Part& p = m.parts[i];
                if (p.kind == PartKind::Hole && p.parent >= 0) out.parts[i].inv = out.parts[p.parent].inv;
            }
            const EyeState st = eye_state(frame);
            for (EyeState& e : out.eyes) e = st;
            break;
        }
        case AnimStyle::Wiggle: {
            // jelly: a travelling wave whose strength grows toward the rim
            FieldDesc fd;
            fd.kind = FieldDesc::Wiggle;
            fd.amp = 0.625 * spec_.amplitude;
            fd.phase = clock_.turns(frame);
            if (m.main_body >= 0) {
                const Part& mb = m.parts[m.main_body];
                double su = 0, sy = 0, suu = 0, syy = 0;
                for (const ModelCell& c : mb.cells) {
                    const double u = c.x - (m.width - 1) * 0.5;
                    su += u;
                    sy += c.y;
                    suu += u * u;
                    syy += static_cast<double>(c.y) * c.y;
                }
                const double n = static_cast<double>(mb.cells.size());
                const double my = sy / n;
                fd.cy = my;
                fd.rx = std::max(2.0, 2.0 * std::sqrt(std::max(0.0, suu / n)));
                fd.ry = std::max(2.0, 2.0 * std::sqrt(std::max(0.0, syy / n - my * my)));
                fd.wave = 1.0 / (0.8 * std::max(4, mb.box.h()));
            }
            out.fields.assign(1, fd);
            for (PartPose& pp : out.parts) pp.field = 0;
            const EyeState st = eye_state(frame);
            for (EyeState& e : out.eyes) e = st;
            break;
        }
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
