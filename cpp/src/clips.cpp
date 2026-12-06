#include "spritegen/clips.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "spritegen/anatomy.hpp"
#include "spritegen/detmath.hpp"
#include "spritegen/render.hpp"
#include "rig_internal.hpp"

namespace spritegen {

// --- names, defaults, parsing ----------------------------------------------------

const char* clip_name(ClipKind k) {
    switch (k) {
        case ClipKind::Idle: return "idle";
        case ClipKind::Walk: return "walk";
        case ClipKind::Run: return "run";
        case ClipKind::Attack: return "attack";
        case ClipKind::Hurt: return "hurt";
        case ClipKind::Jump: return "jump";
    }
    return "?";
}

bool parse_clip_kind(const std::string& s, ClipKind& out) {
    for (int i = 0; i < kClipKinds; ++i)
        if (s == clip_name(static_cast<ClipKind>(i))) {
            out = static_cast<ClipKind>(i);
            return true;
        }
    return false;
}

ClipDefaults clip_defaults(ClipKind k) {
    switch (k) {
        case ClipKind::Idle: return {16, 8, true};
        case ClipKind::Walk: return {8, 10, true};
        case ClipKind::Run: return {6, 12, true};
        case ClipKind::Attack: return {6, 12, false};
        case ClipKind::Hurt: return {4, 10, false};
        case ClipKind::Jump: return {8, 12, false};
    }
    return {8, 12, true};
}

bool parse_clips(const std::string& s, std::vector<ClipSpec>& out) {
    out.clear();
    if (s == "all") {
        for (int i = 0; i < kClipKinds; ++i) out.push_back(ClipSpec{static_cast<ClipKind>(i)});
        return true;
    }
    std::size_t pos = 0;
    while (pos <= s.size()) {
        std::size_t comma = s.find(',', pos);
        if (comma == std::string::npos) comma = s.size();
        std::string item = s.substr(pos, comma - pos);
        ClipSpec c;
        const std::size_t at = item.find('@');
        if (at != std::string::npos) {
            char* end = nullptr;
            const std::string v = item.substr(at + 1);
            c.fps = std::strtod(v.c_str(), &end);
            if (v.empty() || *end || !(c.fps >= 0.1 && c.fps <= 1000)) return false;
            item.resize(at);
        }
        const std::size_t colon = item.find(':');
        if (colon != std::string::npos) {
            char* end = nullptr;
            const std::string v = item.substr(colon + 1);
            const long n = std::strtol(v.c_str(), &end, 10);
            if (v.empty() || *end || n < 1 || n > 1024) return false;
            c.frames = static_cast<int>(n);
            item.resize(colon);
        }
        if (!parse_clip_kind(item, c.kind)) return false;
        for (const ClipSpec& o : out)
            if (o.kind == c.kind) return false;  // each clip once
        out.push_back(c);
        if (comma == s.size()) break;
        pos = comma + 1;
    }
    return !out.empty();
}

// --- timelines -----------------------------------------------------------------

namespace {

enum Ease : uint8_t { kLinear, kIn, kOut, kInOut, kHold };

struct Key {
    double t, v;
    Ease e;  // easing toward the next key
};

double ease(Ease e, double x) {
    switch (e) {
        case kLinear: return x;
        case kIn: return x * x;
        case kOut: return 1 - (1 - x) * (1 - x);
        case kInOut: return x * x * (3 - 2 * x);
        case kHold: return 0;
    }
    return x;
}

template <std::size_t N>
double track(const Key (&k)[N], double tau) {
    if (tau <= k[0].t) return k[0].v;
    for (std::size_t i = 0; i + 1 < N; ++i)
        if (tau < k[i + 1].t) {
            const double x = (tau - k[i].t) / (k[i + 1].t - k[i].t);
            return k[i].v + (k[i + 1].v - k[i].v) * ease(k[i].e, x);
        }
    return k[N - 1].v;
}

// attack "strike": wind-up (frames before .40), hold, a fast strike at .55,
// recovery
constexpr Key kAtkReach[] = {{0, 0, kInOut}, {.40, -1, kHold}, {.48, -1, kIn}, {.55, 1, kOut}, {.80, .3, kInOut}, {1, 0, kLinear}};
constexpr Key kAtkCrouch[] = {{0, 0, kInOut}, {.40, .6, kHold}, {.48, .6, kIn}, {.55, 0, kLinear}, {1, 0, kLinear}};
constexpr Key kAtkLunge[] = {{0, 0, kInOut}, {.40, -.3, kHold}, {.48, -.3, kIn}, {.55, 1, kOut}, {.80, .4, kInOut}, {1, 0, kLinear}};
constexpr Key kAtkJaw[] = {{0, 0, kLinear}, {.40, .5, kHold}, {.48, .5, kIn}, {.55, 1, kOut}, {.75, 0, kLinear}, {1, 0, kLinear}};
constexpr Key kAtkSquash[] = {{0, 0, kInOut}, {.40, .10, kHold}, {.48, .10, kIn}, {.55, -.08, kOut}, {.75, .03, kInOut}, {1, 0, kLinear}};

// hurt: knocked back at once, a damped return
constexpr Key kHurtRecoil[] = {{0, 0, kOut}, {.2, 1, kOut}, {.5, -.15, kInOut}, {.75, .05, kInOut}, {1, 0, kLinear}};
constexpr Key kHurtShake[] = {{0, 0, kHold}, {.1, 1, kHold}, {.3, -1, kHold}, {.45, 0, kLinear}, {1, 0, kLinear}};
constexpr Key kHurtEyes[] = {{0, 0, kOut}, {.08, 1, kHold}, {.7, 0, kLinear}, {1, 0, kLinear}};

// jump: crouch, launch at .30, apex at .56, land at .82, recover
constexpr Key kJumpCrouch[] = {{0, 0, kOut}, {.22, 1, kIn}, {.30, 0, kLinear}, {.80, 0, kOut}, {.88, .7, kInOut}, {1, 0, kLinear}};
constexpr Key kJumpLift[] = {{0, 0, kHold}, {.30, 0, kOut}, {.56, 1, kIn}, {.82, 0, kLinear}, {1, 0, kLinear}};
constexpr Key kJumpSquash[] = {{0, 0, kOut}, {.22, .12, kIn}, {.34, -.12, kInOut}, {.56, 0, kLinear},
                               {.80, -.04, kOut}, {.88, .12, kInOut}, {1, 0, kLinear}};
constexpr Key kJumpTuck[] = {{0, 0, kHold}, {.30, 0, kOut}, {.45, 1, kHold}, {.66, 1, kInOut}, {.82, 0, kLinear}, {1, 0, kLinear}};

}  // namespace

Controls clip_controls(ClipKind kind, double tau) {
    Controls c;
    switch (kind) {
        case ClipKind::Attack:
            c.reach = track(kAtkReach, tau);
            c.crouch = track(kAtkCrouch, tau);
            c.lunge = track(kAtkLunge, tau);
            c.jaw = track(kAtkJaw, tau);
            c.squash = track(kAtkSquash, tau);
            break;
        case ClipKind::Hurt:
            c.recoil = track(kHurtRecoil, tau);
            c.shake = track(kHurtShake, tau);
            c.eye_closure = track(kHurtEyes, tau);
            c.flash = tau >= 0.1 && tau < 0.3 ? 1 : (tau >= 0.5 && tau < 0.65 ? 2 : 0);
            break;
        case ClipKind::Jump:
            c.crouch = track(kJumpCrouch, tau);
            c.lift = track(kJumpLift, tau);
            c.squash = track(kJumpSquash, tau);
            c.tuck = track(kJumpTuck, tau);
            break;
        default: break;
    }
    return c;
}

// --- canvas -----------------------------------------------------------------------

ClipMargins clip_margins(ClipKind k, int W, int H, float amp_f) {
    const double a = std::max(0.0f, amp_f);
    const auto up = [](double v) { return static_cast<int>(std::ceil(v - 1e-9)); };
    switch (k) {
        case ClipKind::Idle: return {1, up(a) + 1, up(a / 2) + 1};
        case ClipKind::Walk: return {std::max(2, up(.04 * W)), std::max(up(1.5 * a) + 1, up(.07 * H)), 1};
        case ClipKind::Run: return {std::max(3, up(.06 * W)), std::max(up(2.1 * a) + 1, up(.10 * H)), 1};
        case ClipKind::Attack: return {std::max(3, up(.10 * W)), std::max(4, up(.13 * H)), 1};
        case ClipKind::Hurt: return {std::max(2, up(.05 * W)), std::max(3, up(.06 * H)), 1};
        case ClipKind::Jump: return {2, std::max(4, up(.16 * H)), 1};
    }
    return {};
}

Canvas canvas_for_clips(const std::vector<ClipSpec>& clips, const AnimSpec& base, int W, int H) {
    ClipMargins m{0, 0, 0};
    for (const ClipSpec& c : clips) {
        const ClipMargins k = clip_margins(c.kind, W, H, base.amplitude);
        m.mx = std::max(m.mx, k.mx);
        m.top = std::max(m.top, k.top);
        m.bot = std::max(m.bot, k.bot);
    }
    Canvas cv;
    cv.w = W + 2 + 2 * m.mx;
    cv.h = H + 2 + m.top + m.bot;
    cv.ox = 1 + m.mx;
    cv.oy = 1 + m.top;
    return cv;
}

bool touches_border(const Image& img) {
    const int W = img.width, H = img.height;
    for (int x = 0; x < W; ++x)
        if (img.pixel(x, 0)[3] || img.pixel(x, H - 1)[3]) return true;
    for (int y = 0; y < H; ++y)
        if (img.pixel(0, y)[3] || img.pixel(W - 1, y)[3]) return true;
    return false;
}

double fit_clip(Animator& anim, Raster1x& raster, const SpriteModel& m, const ClipSpec& clip, const AnimSpec& base,
                const Canvas& cv, std::vector<Image>* frames) {
    static constexpr double kGains[] = {1.0, 0.85, 0.7, 0.55, 0.4};
    FramePose pose;
    Image scratch;
    for (double g : kGains) {
        anim.setup_clip(m, clip, base, cv, g);
        if (frames) frames->resize(anim.frames());
        bool touch = false;
        for (int f = 0; f < anim.frames() && (!touch || g == kGains[4]); ++f) {
            Image& img = frames ? (*frames)[f] : scratch;
            anim.pose(f, pose);
            raster.render(m, pose, cv, img);
            touch = touch || touches_border(img);
        }
        if (!touch || g == kGains[4]) return g;  // the smallest motion even if it still touches
    }
    return kGains[4];
}

// --- the clip driver for cellular-automaton creatures ------------------------------

namespace {

bool has_legs(const SpriteModel& m) {
    return std::any_of(m.chains.begin(), m.chains.end(), [](const ChainDesc& c) { return c.kind == AppendageKind::Leg; });
}

// What moves a CA creature in the walk / run loops.
AnimStyle walk_motion(const SpriteModel& m) {
    if (has_legs(m)) return AnimStyle::Walk;
    if (std::any_of(m.parts.begin(), m.parts.end(), [](const Part& p) { return p.kind == PartKind::Wing; }))
        return AnimStyle::Flap;
    if (m.body == BodyPlan::Jelly) return AnimStyle::Wiggle;
    return AnimStyle::Hop;
}

}  // namespace

void Animator::setup_clip(const SpriteModel& model, const ClipSpec& clip, const AnimSpec& base, const Canvas& canvas,
                          double gain) {
    const ClipDefaults d = clip_defaults(clip.kind);
    const int F = clip.frames > 0 ? clip.frames : d.frames;
    const double fps = clip.fps > 0 ? clip.fps : d.fps;
    const bool run = clip.kind == ClipKind::Run;
    AnimSpec spec = base;
    spec.frames = F;
    spec.fps = fps;
    spec.cycles = clip.cycles;
    const bool rig = !model.rig.empty();
    AnimStyle motion = AnimStyle::None;
    if (clip.kind == ClipKind::Idle) motion = AnimStyle::Idle;
    if (clip.kind == ClipKind::Walk || run) motion = rig ? AnimStyle::Walk : walk_motion(model);
    spec.style = d.loop ? motion : AnimStyle::None;
    if (d.loop && clip.kind != ClipKind::Idle) spec.glance = false;  // eyes look ahead while moving
    if (run && spec.cycles <= 0)  // faster than walking
        spec.cycles = std::max(1, static_cast<int>(std::lround(natural_hz(motion) * 1.6 * F / fps)));
    setup_style(model, spec);  // clock, blinks, glances, ground line; resets the clip state
    if (!d.loop) {
        frames_ = F;
        clock_ = Clock(F, 1);
    }
    canvas_ = canvas;
    clip_mode_ = true;
    gain_ = gain * (run ? 1.4 : 1.0);
    clip_ = ClipInfo{};
    clip_.kind = clip.kind;
    clip_.frames = F;
    clip_.fps = fps;
    clip_.cycles = d.loop ? clock_.cycles() : 1;
    clip_.loop = d.loop;
    clip_.motion = d.loop ? motion : AnimStyle::None;
    clip_.gain = gain;

    // events
    if (d.loop) {
        if (rig && motion == AnimStyle::Walk) {
            // contact: a foot touches down at its gait phase 0
            std::vector<double> phases;
            rig_contact_phases(model.rig, phases);
            std::vector<int> contact;
            for (double ph : phases)
                for (int f = 0; f < F; ++f) {
                    const double a = clock_.turns(f, ph), b = clock_.turns((f + F - 1) % F, ph);
                    if (a == 0 || a < b) contact.push_back(f);
                }
            std::sort(contact.begin(), contact.end());
            contact.erase(std::unique(contact.begin(), contact.end()), contact.end());
            for (int f : contact) clip_.events.push_back(ClipEvent{"contact", f});
        } else if (motion == AnimStyle::Walk || motion == AnimStyle::Hop) {
            // contact: a foot (or the body) touches down
            std::vector<double> phases;
            if (motion == AnimStyle::Hop) phases.push_back(0.0);
            for (const ChainDesc& c : model.chains)
                if (c.kind == AppendageKind::Leg &&
                    std::none_of(phases.begin(), phases.end(), [&](double p) { return p == c.phase; }))
                    phases.push_back(c.phase);
            const bool insect = model.body == BodyPlan::Insect;
            std::vector<int> contact;
            for (double ph : phases)
                for (int f = 0; f < F; ++f) {
                    // swinging: sin > 0 (front-view legs, hop) / cos > 0 (insect tripod)
                    const auto swing = [&](int fr) {
                        return insect && motion == AnimStyle::Walk ? clock_.cos(fr, ph) > 0 : clock_.sin(fr, ph) > 0;
                    };
                    if (!swing(f) && swing((f + F - 1) % F)) contact.push_back(f);
                }
            std::sort(contact.begin(), contact.end());
            contact.erase(std::unique(contact.begin(), contact.end()), contact.end());
            for (int f : contact) clip_.events.push_back(ClipEvent{"contact", f});
        }
    } else {
        int best = 0, apex = 0, launch = -1;
        double best_reach = -1e9, best_lift = 0;
        for (int f = 0; f < F; ++f) {
            const Controls c = clip_controls(clip.kind, oneshot_tau(f));
            if (c.reach > best_reach) {
                best_reach = c.reach;
                best = f;
            }
            if (c.lift > best_lift) {
                best_lift = c.lift;
                apex = f;
            }
            if (launch < 0 && c.lift > 0) launch = f;
        }
        if (clip.kind == ClipKind::Attack) clip_.events.push_back(ClipEvent{"hit", best});
        if (clip.kind == ClipKind::Jump && launch >= 0) {
            int land = F - 1;
            for (int f = apex + 1; f < F; ++f)
                if (clip_controls(clip.kind, oneshot_tau(f)).lift <= 0) {
                    land = f;
                    break;
                }
            clip_.events.push_back(ClipEvent{"launch", launch});
            clip_.events.push_back(ClipEvent{"apex", apex});
            clip_.events.push_back(ClipEvent{"land", land});
        }
    }
}

void Animator::pose_rig(int frame, FramePose& out) const {
    const SpriteModel& m = *model_;
    out.parts.assign(m.parts.size(), PartPose{});
    out.eyes.assign(m.eyes.size(), EyeState{});
    out.fields.clear();
    out.chains.clear();
    out.flash = 0;
    RigDrive in;
    in.clip = clip_.kind;
    in.loop = clip_.loop;
    in.clock = &clock_;
    in.frame = frame;
    in.gain = gain_;
    in.jump = std::max(1.0, std::min(canvas_.oy - 2.5, 0.12 * m.height));
    if (!clip_.loop) {
        in.tau = oneshot_tau(frame);
        in.ctl = clip_controls(clip_.kind, in.tau);
    }
    drive_rig(m, in, out.rig);
    rig_fk(m.rig, out.rig);
    EyeState st;
    if (clip_.loop) {
        st = eye_state(frame);
        if (m.rig.view == View::Side) st.gx = std::fabs(st.gx);  // side views glance forward
    } else {
        st.closure = static_cast<float>(in.ctl.eye_closure);
        if (clip_.kind == ClipKind::Jump) st.gy = static_cast<float>(-0.5 * in.ctl.lift);
        if (clip_.kind == ClipKind::Attack && m.rig.view == View::Side) st.gx = 0.6f;
        out.flash = in.ctl.flash;
    }
    for (EyeState& e : out.eyes) e = st;
}

void Animator::oneshot_body(double tau, double& sx, double& sy, double& dy) const {
    const Controls c = clip_controls(clip_.kind, tau);
    const double g = gain_;
    double approach = 0, squash = c.squash, lift = 0, shake = 0;
    switch (clip_.kind) {
        case ClipKind::Attack:
            approach = 0.12 * c.lunge;  // lunges toward the viewer
            lift = std::max(0.0, c.lunge);
            break;
        case ClipKind::Hurt:
            approach = -0.06 * c.recoil;  // knocked away
            squash += 0.06 * c.recoil;
            lift = 0.5 * c.recoil;
            shake = 0.6 * c.shake;
            break;
        case ClipKind::Jump: {
            const double height = std::max(1.0, std::min(canvas_.oy - 2.5, 0.12 * model_->height));
            lift = height * c.lift;
            break;
        }
        default: break;
    }
    sx = (1 + g * approach) * (1 + g * squash);
    sy = (1 + g * approach) * (1 - g * squash);
    dy = g * (shake - lift);
}

void Animator::pose_oneshot(int frame, FramePose& out) const {
    const SpriteModel& m = *model_;
    const double tau = oneshot_tau(frame);
    const Controls c = clip_controls(clip_.kind, tau);
    // the whole body scales about its feet (u = 0, the ground line) and moves
    // up: symmetric, so front-view creatures stay mirror symmetric
    double sx, sy, dy;
    oneshot_body(tau, sx, sy, dy);
    const Affine2 inv = Affine2::scaled(sx, sy, 0.0, ground_, 0.0, dy);
    for (std::size_t i = 0; i < m.parts.size(); ++i)
        if (m.parts[i].kind != PartKind::Chain) out.parts[i].inv = inv;
    EyeState st;
    st.closure = static_cast<float>(c.eye_closure);
    if (clip_.kind == ClipKind::Jump) st.gy = static_cast<float>(-0.5 * c.lift);
    for (EyeState& e : out.eyes) e = st;
    out.flash = c.flash;
}

void Animator::pose_chain_oneshot(const SpriteModel& m, const ChainDesc& c, int frame, double hip_u, double hip_y,
                                  ChainPose& cp) const {
    const double tau = oneshot_tau(frame);
    if (c.kind == AppendageKind::Leg) {
        if (c.n != 2 || m.body == BodyPlan::Insect) return;  // top view: the legs move with the body
        // feet stay planted while the body crouches; in the air they follow
        // the body, pulled up by the tuck
        double fu = c.root_u, fy = c.root_y;
        for (int k = 0; k < c.n; ++k) {
            fu += c.len[k] * detmath::cos_turns(c.rest[k]);
            fy += c.len[k] * detmath::sin_turns(c.rest[k]);
        }
        const double L = c.len[0] + c.len[1];
        const double tu = fu + (hip_u - c.root_u);
        double ty = fy + (hip_y - c.root_y) - gain_ * clip_controls(clip_.kind, tau).tuck * 0.35 * L;
        if (fy >= c.ground_y - 0.5) ty = std::min(ty, c.ground_y);
        solve_two_bone(hip_u, hip_y, tu, ty, c.len[0], c.len[1], -1.0, cp.angle[0], cp.angle[1]);
        return;
    }
    // antennae, horns, tentacles: follow-through, the tips lag behind the
    // vertical motion of their root
    const double d = 0.04;
    double sx0, sy0, dy0, sx1, sy1, dy1;
    oneshot_body(std::max(0.0, tau - d), sx0, sy0, dy0);
    oneshot_body(std::min(1.0, tau + d), sx1, sy1, dy1);
    (void)sx0;
    (void)sx1;
    const double y0 = ground_ + (c.root_y - ground_) * sy0 + dy0, y1 = ground_ + (c.root_y - ground_) * sy1 + dy1;
    const double k = c.kind == AppendageKind::Horn ? 0.01 : 0.03;
    const double off = std::clamp(k * (y1 - y0), -0.06, 0.06);  // moving up: y1 < y0, tips swing down
    for (int j = 0; j < c.n; ++j) cp.angle[j] = c.rest[j] + off * (j + 1.0) / c.n;
}

}  // namespace spritegen
