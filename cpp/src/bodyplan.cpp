#include <algorithm>
#include <cmath>

#include "spritegen/anatomy.hpp"
#include "spritegen/detmath.hpp"
#include "spritegen/model.hpp"
#include "spritegen/rng.hpp"

namespace spritegen {

namespace {

constexpr double kSoft = 0.15;

double membership(const Primitive& p, double u, double y) {
    double rho;
    if (p.kind == Primitive::Ellipse) {
        const double a = (u - p.u0) / p.rx, b = (y - p.y0) / p.ry;
        rho = std::sqrt(a * a + b * b);
    } else {
        const double vx = p.u1 - p.u0, vy = p.y1 - p.y0;
        const double len2 = vx * vx + vy * vy;
        double t = len2 > 0 ? ((u - p.u0) * vx + (y - p.y0) * vy) / len2 : 0;
        t = std::clamp(t, 0.0, 1.0);
        const double dx = u - (p.u0 + t * vx), dy = y - (p.y0 + t * vy);
        rho = std::sqrt(dx * dx + dy * dy) / p.rx;
    }
    return detmath::smoothstep(1 + kSoft, 1 - kSoft, rho);
}

// 4-connected components of the padded map; returns labels (0 = empty)
int components(const uint8_t* map, int pitch, int w, int h, std::vector<int>& lab, std::vector<int>& sizes) {
    lab.assign(static_cast<std::size_t>(w) * h, 0);
    sizes.assign(1, 0);
    std::vector<int> stack;
    int n = 0;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            if (!map[(y + 1) * pitch + (x + 1)] || lab[static_cast<std::size_t>(y) * w + x]) continue;
            ++n;
            sizes.push_back(0);
            stack.assign(1, y * w + x);
            lab[static_cast<std::size_t>(y) * w + x] = n;
            while (!stack.empty()) {
                const int k = stack.back();
                stack.pop_back();
                ++sizes[n];
                const int cx = k % w, cy = k / w;
                const int nb[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                for (const auto& d : nb) {
                    const int nx = cx + d[0], ny = cy + d[1];
                    if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
                    if (!map[(ny + 1) * pitch + (nx + 1)] || lab[static_cast<std::size_t>(ny) * w + nx]) continue;
                    lab[static_cast<std::size_t>(ny) * w + nx] = n;
                    stack.push_back(ny * w + nx);
                }
            }
        }
    return n;
}

void post_ca(void* ctx, uint8_t* map, int pitch, int w, int h) {
    const BodyPlanData& d = *static_cast<const BodyPlanData*>(ctx);
    const double mid = (w - 1) * 0.5;
    auto set = [&](int x, int y) {
        if (x >= 0 && y >= 0 && x < w && y < h) map[(y + 1) * pitch + (x + 1)] = 1;
    };
    std::vector<int> lab, sizes;
    // reconnect a head that the automaton separated from the torso
    if (d.bridge) {
        components(map, pitch, w, h, lab, sizes);
        const int hy = std::clamp(static_cast<int>(std::lround(d.head_y)), 0, h - 1);
        const int ty = std::clamp(static_cast<int>(std::lround(d.torso_y)), 0, h - 1);
        const int x0 = static_cast<int>(std::floor(mid)), x1 = static_cast<int>(std::ceil(mid));
        const int lh = lab[static_cast<std::size_t>(hy) * w + x0], lt = lab[static_cast<std::size_t>(ty) * w + x0];
        if (lh == 0 || lt == 0 || lh != lt) {
            for (int y = std::min(hy, ty); y <= std::max(hy, ty); ++y)
                for (int x = x0 - 1; x <= x1 + 1; ++x) set(x, y);
        }
    }
    // drop small debris far from the main mass
    const int n = components(map, pitch, w, h, lab, sizes);
    int main = 0;
    for (int i = 1; i <= n; ++i)
        if (sizes[i] > sizes[main]) main = i;
    if (main == 0) return;
    for (int i = 1; i <= n; ++i) {
        if (i == main || sizes[i] >= 4) continue;
        bool near = false;
        for (int y = 0; y < h && !near; ++y)
            for (int x = 0; x < w && !near; ++x) {
                if (lab[static_cast<std::size_t>(y) * w + x] != i) continue;
                for (int dy = -3; dy <= 3 && !near; ++dy)
                    for (int dx = -3; dx <= 3 && !near; ++dx) {
                        const int nx = x + dx, ny = y + dy;
                        if (nx >= 0 && ny >= 0 && nx < w && ny < h && lab[static_cast<std::size_t>(ny) * w + nx] == main)
                            near = true;
                    }
            }
        if (!near)
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x)
                    if (lab[static_cast<std::size_t>(y) * w + x] == i) map[(y + 1) * pitch + (x + 1)] = 0;
    }
}

Primitive ellipse(double u, double y, double rx, double ry) {
    Primitive p;
    p.kind = Primitive::Ellipse;
    p.u0 = u;
    p.y0 = y;
    p.rx = rx;
    p.ry = ry;
    return p;
}

Primitive capsule(double u0, double y0, double u1, double y1, double r) {
    Primitive p;
    p.kind = Primitive::Capsule;
    p.u0 = u0;
    p.y0 = y0;
    p.u1 = u1;
    p.y1 = y1;
    p.rx = r;
    return p;
}

}  // namespace

GenHooks BodyPlanData::hooks() const {
    GenHooks h;
    h.fill_prob = prob.data();
    h.ca_steps = ca_steps;
    h.post_ca = &post_ca;
    h.ctx = const_cast<BodyPlanData*>(this);
    return h;
}

double body_plan_shape(const BodyPlanData& d, int x, int y) {
    const double u = std::fabs(x - (d.width - 1) * 0.5);
    double s = 0;
    for (const Primitive& p : d.prims) s = std::max(s, membership(p, u, y));
    return s;
}

bool make_body_plan(BodyPlan plan, uint64_t seed, int W, int H, BodyPlanData& d, bool appendages) {
    d = BodyPlanData{};
    // skeleton creatures (and the Any pick) are resolved by the pipeline
    if (plan == BodyPlan::Classic || is_rig_body(plan) || plan == BodyPlan::Any || W < 12 || H < 12) return false;
    FeatureRng rng(seed, salt("body"));
    if (plan == BodyPlan::Random) {
        const BodyPlan all[] = {BodyPlan::Blob, BodyPlan::Jelly, BodyPlan::Beast, BodyPlan::Insect, BodyPlan::Flyer};
        plan = all[rng.below(5)];
    }
    d.plan = plan;
    d.width = W;
    d.height = H;
    d.half = (W + 1) / 2;
    const double hw = W * 0.5;  // half width in cells
    auto R = [&](double lo, double hi) { return rng.range(lo, hi); };
    // looser than "solid": the automaton keeps its organic texture
    const double p_in = R(0.70, 0.82), p_out = R(0.08, 0.16);

    switch (plan) {
        case BodyPlan::Blob: {
            const double cy = R(0.55, 0.66) * H, ry = R(0.26, 0.36) * H, rx = R(0.65, 0.95) * hw;
            d.prims.push_back(ellipse(0, cy, rx, ry));
            d.prims.push_back(ellipse(0, cy + 0.35 * ry, std::min(0.98 * hw, rx * R(1.0, 1.15)), 0.6 * ry));  // base
            const int lumps = rng.below(4);
            for (int i = 0; i < lumps; ++i) {
                const double ang = R(-0.45, 0.1);  // upper half of the outline, in turns
                const double lu = std::fabs(rx * 0.85 * detmath::cos_turns(ang));
                const double ly = cy + ry * 0.85 * detmath::sin_turns(ang);
                const double lr = R(0.12, 0.22) * std::min(rx, ry);
                d.prims.push_back(ellipse(lu, ly, lr * 1.2, lr));
            }
            if (rng.chance(0.35)) {  // eye stalks
                const double su = R(0.15, 0.45) * rx;
                const double tip_u = su + R(0.0, 0.15) * hw;  // one draw per statement:
                const double tip_y = cy - ry - R(0.15, 0.3) * H;  // argument order is unspecified
                d.prims.push_back(capsule(su, cy - 0.6 * ry, tip_u, tip_y, std::max(2.0, 0.05 * W)));
            }
            d.natural_anim = AnimStyle::Wiggle;
            break;
        }
        case BodyPlan::Jelly: {
            const double cy = R(0.28, 0.38) * H, rx = R(0.55, 0.85) * hw, ry = R(0.20, 0.30) * H;
            d.prims.push_back(ellipse(0, cy, rx, ry));
            const int n = appendages ? 0 : 2 + rng.below(2);  // tentacles per side (chains instead)
            const double r = std::max(1.6, 0.035 * W);
            for (int i = 0; i < n; ++i) {
                const double u = (i + 0.6) / (n + 0.2) * rx * 0.95;
                const double len = R(0.30, 0.55) * H;
                const double drift = R(-0.10, 0.16) * hw;
                d.prims.push_back(capsule(u, cy + 0.5 * ry, u + 0.5 * drift, cy + 0.5 * ry + 0.5 * len, r * 1.2));
                d.prims.push_back(capsule(u + 0.5 * drift, cy + 0.5 * ry + 0.5 * len, u + drift,
                                          std::min(H - 2.0, cy + 0.5 * ry + len), r));
            }
            d.natural_anim = AnimStyle::Wiggle;
            break;
        }
        case BodyPlan::Beast: {
            const double ty = R(0.52, 0.62) * H, trx = R(0.45, 0.70) * hw, try_ = R(0.16, 0.24) * H;
            const double hr = R(0.24, 0.34) * hw;
            const double hy = std::max(hr + 1.0, ty - try_ - 0.6 * hr);
            d.prims.push_back(ellipse(0, ty, trx, try_));
            d.prims.push_back(ellipse(0, hy, hr * R(0.9, 1.25), hr));
            const double legu = R(0.30, 0.65) * trx;
            const double leg_end = R(0.88, 0.97) * H, leg_r = std::max(2.0, R(0.05, 0.09) * W), leg_dx = R(-0.05, 0.18);
            if (!appendages)  // otherwise the legs are rigged chains
                d.prims.push_back(capsule(legu, ty + 0.5 * try_, legu + leg_dx * hw, leg_end, leg_r));
            if (rng.chance(0.5)) {  // arms
                const double hand_u = R(0.75, 0.95) * hw;
                const double hand_y = ty + R(-0.25, 0.2) * H;
                d.prims.push_back(capsule(0.85 * trx, ty - 0.3 * try_, hand_u, hand_y, std::max(1.8, 0.045 * W)));
            }
            if (rng.chance(0.5)) {  // horns or ears
                const double tip_u = R(0.7, 1.2) * hr;
                const double tip_y = hy - R(1.2, 1.7) * hr;
                d.prims.push_back(capsule(0.5 * hr, hy - 0.5 * hr, tip_u, tip_y, std::max(1.5, 0.045 * W)));
            }
            d.bridge = true;
            d.head_y = hy;
            d.torso_y = ty;
            d.natural_anim = AnimStyle::Walk;
            break;
        }
        case BodyPlan::Insect: {  // seen from above
            const double hy = R(0.13, 0.18) * H, hr = R(0.16, 0.24) * hw;
            const double thy = R(0.34, 0.40) * H, abdy = R(0.62, 0.70) * H;
            d.prims.push_back(ellipse(0, hy, hr, hr * 0.9));
            const double thh = R(0.10, 0.13) * H;
            d.prims.push_back(ellipse(0, thy, R(0.24, 0.34) * hw, thh));
            d.thorax_y = thy;
            d.thorax_h = 2 * thh;
            const double abd_rx = R(0.34, 0.50) * hw;
            const double abd_ry = R(0.20, 0.27) * H;
            d.prims.push_back(ellipse(0, abdy, abd_rx, abd_ry));
            if (rng.chance(0.5))  // mandibles
                d.prims.push_back(capsule(0.4 * hr, hy - 0.6 * hr, 0.9 * hr, hy - 1.4 * hr, std::max(1.5, 0.04 * W)));
            d.bridge = true;
            d.head_y = hy;
            d.torso_y = abdy;
            d.natural_anim = AnimStyle::Walk;
            break;
        }
        case BodyPlan::Flyer: {
            const double by = R(0.50, 0.58) * H, brx = R(0.20, 0.28) * hw, bry = R(0.20, 0.28) * H;
            const double hr = R(0.18, 0.24) * hw;
            const double hy = std::max(hr + 1.0, by - bry - 0.4 * hr);
            d.prims.push_back(ellipse(0, by, brx, bry));
            d.prims.push_back(ellipse(0, hy, hr, hr));
            if (rng.chance(0.6)) {  // tail
                const double tip_u = R(0.0, 0.1) * hw;
                const double tip_y = std::min(H - 2.0, by + bry + R(0.1, 0.25) * H);
                d.prims.push_back(capsule(0, by + 0.8 * bry, tip_u, tip_y, std::max(1.6, 0.04 * W)));
            }
            d.bridge = true;
            d.head_y = hy;
            d.torso_y = by;
            d.wings = true;
            d.wing.shoulder_u = 0.6 * brx;
            d.wing.shoulder_y = by - R(0.25, 0.5) * bry;
            d.wing.span = hw - d.wing.shoulder_u - 1;
            d.wing.height = R(0.30, 0.50) * H;
            d.natural_anim = AnimStyle::Flap;
            break;
        }
        default: return false;
    }

    static const int steps[4] = {3, 4, 4, 5};
    d.ca_steps = steps[FeatureRng(seed, salt("ca")).below(4)];
    d.prob.assign(static_cast<std::size_t>(d.half) * H, 0.0f);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < d.half; ++x) {
            const double s = body_plan_shape(d, x, y);
            d.prob[static_cast<std::size_t>(y) * d.half + x] = static_cast<float>(p_out + (p_in - p_out) * s);
        }
    return true;
}

void add_wings(SpriteModel& m, const BodyPlanData& d) {
    if (!d.wings || m.main_body < 0) return;
    const int W = m.width, H = m.height;
    const double mid = (W - 1) * 0.5;
    // grow one wing with a small automaton on its own grid
    const int gw = std::max(4, static_cast<int>(d.wing.span)), gh = std::max(4, static_cast<int>(d.wing.height));
    FeatureRng rng(m.seed, salt("wing"));
    const int pitch = gw + 2;
    std::vector<uint8_t> a(static_cast<std::size_t>(pitch) * (gh + 2), 0), b = a;
    const double tip_up = rng.range(-0.05, 0.45) * gh;
    const double taper = rng.range(0.10, 0.30);
    const int notches = rng.below(4);  // scalloped trailing edge
    for (int y = 0; y < gh; ++y)
        for (int x = 0; x < gw; ++x) {
            // wedge from the shoulder (x = 0, y = gh/2) to a raised tip
            const double t = (x + 0.5) / gw;
            const double centre = gh * 0.5 - t * tip_up;
            double half = gh * (0.42 - taper * t);
            if (notches && y + 0.5 > centre)
                half *= 0.75 + 0.25 * std::fabs(detmath::sin_turns(t * (notches + 0.5)));
            const double inside = detmath::smoothstep(half + 1.5, half - 1.5, std::fabs(y + 0.5 - centre));
            a[(y + 1) * pitch + (x + 1)] = rng.uniform() < 0.12 + 0.68 * inside;
        }
    for (int step = 0; step < 3; ++step) {
        for (int y = 1; y <= gh; ++y)
            for (int x = 1; x <= gw; ++x) {
                const int i = y * pitch + x;
                const int n = a[i - pitch - 1] + a[i - pitch] + a[i - pitch + 1] + a[i - 1] + a[i + 1] +
                              a[i + pitch - 1] + a[i + pitch] + a[i + pitch + 1];
                b[i] = a[i] ? n >= 4 : n > 5;
            }
        a.swap(b);
    }
    // keep the component that touches the shoulder column
    std::vector<int> lab, sizes;
    components(a.data(), pitch, gw, gh, lab, sizes);
    int keep = 0, best = 0;
    for (int y = 0; y < gh; ++y)
        for (int x = 0; x < 2; ++x) {
            const int l = lab[static_cast<std::size_t>(y) * gw + x];
            if (l && sizes[l] > best) {
                best = sizes[l];
                keep = l;
            }
        }
    if (!keep) return;
    // copies: appending wings to m.parts may reallocate it
    const int mb_lifetime = m.parts[m.main_body].lifetime;
    const uint32_t mb_lit = m.parts[m.main_body].outline_lit, mb_shadow = m.parts[m.main_body].outline_shadow;
    for (int side = 0; side < 2; ++side) {
        Part wing;
        wing.kind = PartKind::Wing;
        wing.z = -1;  // behind the body
        wing.outline = m.outline;
        wing.lifetime = mb_lifetime;
        wing.outline_lit = mb_lit;
        wing.outline_shadow = mb_shadow;
        for (int y = 0; y < gh; ++y)
            for (int x = 0; x < gw; ++x) {
                if (lab[static_cast<std::size_t>(y) * gw + x] != keep) continue;
                const double u = d.wing.shoulder_u + x;
                const int cx = static_cast<int>(std::lround(side ? mid + u : mid - u));
                const int cy = static_cast<int>(std::lround(d.wing.shoulder_y - gh * 0.5 + y));
                if (cx < 0 || cy < 0 || cx >= W || cy >= H) continue;
                // classic-style colour: lighter toward the leading edge
                const std::vector<Color>& sc = m.classic.scheme;
                const double t = std::clamp(0.25 + 0.6 * (1.0 - static_cast<double>(y) / gh) +
                                                0.3 * m.classic.field1_at(m.classic.col_x[cx], cy),
                                            0.0, 1.0);
                const Color& c = sc[static_cast<std::size_t>(t * (sc.size() - 1))];
                auto to8 = [](float v) {
                    return static_cast<uint32_t>(std::clamp(static_cast<double>(v), 0.0, 1.0) * 255.0 + 0.5);
                };
                wing.cells.push_back(
                    ModelCell{static_cast<int16_t>(cx), static_cast<int16_t>(cy),
                              to8(c.r) | (to8(c.g) << 8) | (to8(c.b) << 16) | 0xFF000000u});
            }
        if (side) {
            std::sort(wing.cells.begin(), wing.cells.end(), [](const ModelCell& p, const ModelCell& q) {
                return p.y != q.y ? p.y < q.y : p.x < q.x;
            });
        }
        if (!wing.cells.empty()) m.parts.push_back(std::move(wing));
    }
    m.rebuild_labels();
    m.compute_relations();
    m.wing_shoulder = d.wing.shoulder_u;
    m.wing_span = gw;
    // the wing pivots at its shoulder
    for (Part& p : m.parts)
        if (p.kind == PartKind::Wing)
            p.pivot = Vec2{static_cast<float>(p.centroid.x < mid ? mid - d.wing.shoulder_u : mid + d.wing.shoulder_u),
                           static_cast<float>(d.wing.shoulder_y)};
}

}  // namespace spritegen
