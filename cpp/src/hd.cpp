#include "spritegen/hd.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

#include "spritegen/anatomy.hpp"
#include "spritegen/detmath.hpp"
#include "spritegen/eyes.hpp"
#include "spritegen/palette.hpp"
#include "spritegen/raster_util.hpp"
#include "spritegen/shading.hpp"
#include "spritegen/skin.hpp"

namespace spritegen {

namespace {

// Catmull-Rom weights for fraction t (interpolating: passes through samples)
inline void cr_weights(double t, double w[4]) {
    const double t2 = t * t, t3 = t2 * t;
    w[0] = (-t3 + 2 * t2 - t) * 0.5;
    w[1] = (3 * t3 - 5 * t2 + 2) * 0.5;
    w[2] = (-3 * t3 + 4 * t2 + t) * 0.5;
    w[3] = (t3 - t2) * 0.5;
}

inline uint32_t luma(uint32_t c) { return (c & 0xFF) + ((c >> 8) & 0xFF) + ((c >> 16) & 0xFF); }

inline uint32_t with_alpha(uint32_t c, double a) {
    const uint32_t al = static_cast<uint32_t>(std::clamp(a, 0.0, 1.0) * ((c >> 24) & 0xFF) + 0.5);
    return (c & 0x00FFFFFFu) | (al << 24);
}

}  // namespace

bool parse_hd_color(const char* s, HdColor& out) {
    const std::string v = s;
    if (v == "auto") out = HdColor::Auto;
    else if (v == "vote") out = HdColor::Vote;
    else if (v == "shade") out = HdColor::Shade;
    else if (v == "cells") out = HdColor::Cells;
    else return false;
    return true;
}

void RasterHD::prepare(const SpriteModel& m, const HdSpec& spec) {
    spec_ = spec;
    const int S = std::max(1, spec.scale);
    const bool enhanced = !m.ramps.body.empty() && m.parts.size() &&
                          std::any_of(m.parts.begin(), m.parts.end(), [](const Part& p) {
                              return std::any_of(p.cells.begin(), p.cells.end(),
                                                 [](const ModelCell& c) { return c.shade > 0; });
                          });
    HdColor mode = spec.color;
    if (mode == HdColor::Auto) mode = enhanced ? HdColor::Shade : HdColor::Vote;
    if (mode == HdColor::Shade && !enhanced) mode = HdColor::Vote;

    parts_.assign(m.parts.size(), PartRaster{});
    std::vector<uint8_t> inside, outside;
    std::vector<double> din, dout, sdl, shl;
    std::vector<uint32_t> cell_col;
    std::vector<uint8_t> cell_ramp;
    for (std::size_t pi = 0; pi < m.parts.size(); ++pi) {
        const Part& p = m.parts[pi];
        if (p.cells.empty() || p.kind == PartKind::Chain) continue;
        PartRaster& r = parts_[pi];
        const int pad = static_cast<int>(std::ceil(spec.outline)) + 3;
        r.x0 = p.box.x0 - pad;
        r.y0 = p.box.y0 - pad;
        r.cw = p.box.w() + 2 * pad;
        r.ch = p.box.h() + 2 * pad;
        // signed distance lattice at cell centres: -(d - 1/2) inside, +(d - 1/2) outside
        const std::size_t n = static_cast<std::size_t>(r.cw) * r.ch;
        inside.assign(n, 0);
        cell_col.assign(n, 0);
        cell_ramp.assign(n, 0);
        shl.assign(n, -1.0);
        for (const ModelCell& c : p.cells) {
            const std::size_t k = static_cast<std::size_t>(c.y - r.y0) * r.cw + (c.x - r.x0);
            inside[k] = 1;
            cell_col[k] = c.rgba;
            cell_ramp[k] = c.ramp;
            shl[k] = c.shade;
        }
        outside.assign(n, 0);
        for (std::size_t k = 0; k < n; ++k) outside[k] = !inside[k];
        edt_squared(inside, r.cw, r.ch, din);    // distance of inside cells to the outside
        edt_squared(outside, r.cw, r.ch, dout);  // distance of outside cells to the inside
        sdl.assign(n, 0.0);
        for (std::size_t k = 0; k < n; ++k)
            sdl[k] = inside[k] ? -(std::sqrt(din[k]) - 0.5) : (std::sqrt(dout[k]) - 0.5);
        // extend the shade lattice outward, ring by ring, so interpolation
        // near the edge does not pull toward zero
        if (mode == HdColor::Shade) {
            std::vector<double> next;
            for (int pass = 0; pass < 3; ++pass) {
                next = shl;
                for (int y = 0; y < r.ch; ++y)
                    for (int x = 0; x < r.cw; ++x) {
                        if (shl[static_cast<std::size_t>(y) * r.cw + x] >= 0) continue;
                        double sum = 0;
                        int cnt = 0;
                        for (int dy = -1; dy <= 1; ++dy)
                            for (int dx = -1; dx <= 1; ++dx) {
                                const int nx = x + dx, ny = y + dy;
                                if (nx < 0 || ny < 0 || nx >= r.cw || ny >= r.ch) continue;
                                const double q = shl[static_cast<std::size_t>(ny) * r.cw + nx];
                                if (q >= 0) {
                                    sum += q;
                                    ++cnt;
                                }
                            }
                        if (cnt) next[static_cast<std::size_t>(y) * r.cw + x] = sum / cnt;
                    }
                shl.swap(next);
            }
        }

        r.w = r.cw * S;
        r.h = r.ch * S;
        r.sd.assign(static_cast<std::size_t>(r.w) * r.h, 0.0f);
        r.col.assign(static_cast<std::size_t>(r.w) * r.h, 0u);
        const auto lat = [&](const std::vector<double>& v, int x, int y) {
            x = std::clamp(x, 0, r.cw - 1);
            y = std::clamp(y, 0, r.ch - 1);
            return v[static_cast<std::size_t>(y) * r.cw + x];
        };
        for (int j = 0; j < r.h; ++j) {
            const double fy = (j + 0.5) / S - 0.5;  // lattice coordinates
            const int iy = static_cast<int>(std::floor(fy));
            double wy[4];
            cr_weights(fy - iy, wy);
            for (int i = 0; i < r.w; ++i) {
                const double fx = (i + 0.5) / S - 0.5;
                const int ix = static_cast<int>(std::floor(fx));
                double wx[4];
                cr_weights(fx - ix, wx);
                double v = 0;
                for (int b = 0; b < 4; ++b)
                    for (int a = 0; a < 4; ++a) v += wy[b] * wx[a] * lat(sdl, ix - 1 + a, iy - 1 + b);
                const std::size_t k = static_cast<std::size_t>(j) * r.w + i;
                r.sd[k] = static_cast<float>(v);
                if (v >= spec.outline + 0.5) continue;
                // colour
                uint32_t c = 0;
                if (mode == HdColor::Cells || mode == HdColor::Vote) {
                    // the 2x2 nearest cell centres that are inside the part
                    const double tx = fx - ix, ty = fy - iy;
                    const double w4[4] = {(1 - tx) * (1 - ty), tx * (1 - ty), (1 - tx) * ty, tx * ty};
                    uint32_t cand[4];
                    double wsum[4] = {0, 0, 0, 0};
                    int nc = 0;
                    double best_w = -1;
                    for (int q = 0; q < 4; ++q) {
                        const int cx = ix + (q & 1), cy = iy + (q >> 1);
                        if (cx < 0 || cy < 0 || cx >= r.cw || cy >= r.ch) continue;
                        const std::size_t ck = static_cast<std::size_t>(cy) * r.cw + cx;
                        if (!inside[ck]) continue;
                        if (mode == HdColor::Cells) {
                            if (w4[q] > best_w) {
                                best_w = w4[q];
                                c = cell_col[ck];
                            }
                            continue;
                        }
                        int slot = 0;
                        while (slot < nc && cand[slot] != cell_col[ck]) ++slot;
                        if (slot == nc) cand[nc++] = cell_col[ck];
                        wsum[slot] += w4[q];
                    }
                    if (mode == HdColor::Vote) {
                        for (int q = 0; q < nc; ++q)
                            if (wsum[q] > best_w || (wsum[q] == best_w && luma(cand[q]) < luma(c))) {
                                best_w = wsum[q];
                                c = cand[q];
                            }
                    }
                    if (!c) {  // outside the 2x2: nearest inside cell of the lattice
                        const int cx = std::clamp(static_cast<int>(std::lround(fx)), 0, r.cw - 1);
                        const int cy = std::clamp(static_cast<int>(std::lround(fy)), 0, r.ch - 1);
                        c = cell_col[static_cast<std::size_t>(cy) * r.cw + cx];
                    }
                } else {
                    // shade: interpolated lighting, quantized to the cell's ramp
                    double sv = 0;
                    for (int b = 0; b < 4; ++b)
                        for (int a = 0; a < 4; ++a) sv += wy[b] * wx[a] * std::max(0.0, lat(shl, ix - 1 + a, iy - 1 + b));
                    const int cx = std::clamp(static_cast<int>(std::lround(fx)), 0, r.cw - 1);
                    const int cy = std::clamp(static_cast<int>(std::lround(fy)), 0, r.ch - 1);
                    const std::size_t ck = static_cast<std::size_t>(cy) * r.cw + cx;
                    const uint8_t ramp = inside[ck] ? cell_ramp[ck] : (p.kind == PartKind::Hole ? 3 : 0);
                    const std::vector<uint32_t>& rr = ramp == 1   ? m.ramps.belly
                                                      : ramp == 2 ? m.ramps.accent
                                                      : ramp == 3 ? m.ramps.hole
                                                                  : m.ramps.body;
                    const int N = static_cast<int>(rr.size());
                    const int idx = std::clamp(static_cast<int>(std::floor(std::clamp(sv, 0.0, 1.0) * (N - 1) + 0.5)), 0, N - 1);
                    c = rr[idx];
                    if (inside[ck] && (p.kind == PartKind::Hole) && cell_col[ck] != 0 && m.ramps.hole.size() &&
                        std::find(m.ramps.hole.begin(), m.ramps.hole.end(), cell_col[ck]) == m.ramps.hole.end())
                        c = cell_col[ck];  // mouths / special cells keep their colour
                }
                r.col[k] = c;
            }
        }
        r.valid = true;
    }
}

double RasterHD::sample_sd(const PartRaster& r, double x, double y) const {
    // bilinear in the HD raster; x, y are cell coordinates
    const int S = spec_.scale;
    const double fx = (x - r.x0 + 0.5) * S - 0.5, fy = (y - r.y0 + 0.5) * S - 0.5;
    const int ix = static_cast<int>(std::floor(fx)), iy = static_cast<int>(std::floor(fy));
    if (ix < 0 || iy < 0 || ix + 1 >= r.w || iy + 1 >= r.h) return 1e9;
    const double tx = fx - ix, ty = fy - iy;
    const float* p = &r.sd[static_cast<std::size_t>(iy) * r.w + ix];
    return (1 - ty) * ((1 - tx) * p[0] + tx * p[1]) + ty * ((1 - tx) * p[r.w] + tx * p[r.w + 1]);
}

uint32_t RasterHD::sample_col(const PartRaster& r, double x, double y) const {
    const int S = spec_.scale;
    const int ix = static_cast<int>(std::floor((x - r.x0 + 0.5) * S));
    const int iy = static_cast<int>(std::floor((y - r.y0 + 0.5) * S));
    if (ix < 0 || iy < 0 || ix >= r.w || iy >= r.h) return 0;
    return r.col[static_cast<std::size_t>(iy) * r.w + ix];
}

template <class Fill, class Outline>
void RasterHD::render_skin(const SpriteModel& m, const FramePose& pose, const Canvas& cv, const Part& part, Image& out,
                           Fill& put_fill, Outline& put_outline, double ow_max) const {
    const Rig& r = m.rig;
    const int S = std::max(1, spec_.scale);
    const double xc = (m.width - 1) * 0.5;
    const int layer = part.z;
    RigPose rest;
    const RigPose* rp = &pose.rig;
    if (rp->world.size() != r.bones.size()) {
        rig_fk(r, rest);
        rp = &rest;
    }
    // the 1x silhouette of the layer: its edges are lit and shaded as in the
    // original colouring, at every scale. Its cells are fixed to the
    // creature's own frame, so sub-pixel moves shift the whole picture.
    SkinRaster sr;
    if (!sr.cover(m, *rp, layer, true)) return;
    sr.sample_cells(m, *rp, true);
    const SkinField& field = sr.field();
    double u0, y0, u1, y1;
    if (!field.bounds(u0, y0, u1, y1)) return;
    const double grow = ow_max + field.max_k() * 0.25 + field.max_disp() + 1.0;
    double ou0 = 1e30, oy0 = 1e30, ou1 = -1e30, oy1 = -1e30;
    for (int k = 0; k < 4; ++k) {
        double ou, oy;
        rig_to_output(r, *rp, k & 1 ? u1 + grow : u0 - grow, k & 2 ? y1 + grow : y0 - grow, ou, oy);
        ou0 = std::min(ou0, ou);
        oy0 = std::min(oy0, oy);
        ou1 = std::max(ou1, ou);
        oy1 = std::max(oy1, oy);
    }
    const int X0 = std::max(0, static_cast<int>(std::floor((ou0 + xc + cv.ox + 0.5) * S)));
    const int X1 = std::min(out.width - 1, static_cast<int>(std::ceil((ou1 + xc + cv.ox + 0.5) * S)));
    const int Y0 = std::max(0, static_cast<int>(std::floor((oy0 + cv.oy + 0.5) * S)));
    const int Y1 = std::min(out.height - 1, static_cast<int>(std::ceil((oy1 + cv.oy + 0.5) * S)));
    // outline colours as in the 1x renderer: an outline cell is lit if every
    // covered neighbour sees it in a lit direction (k: down, right, up, left)
    const uint32_t dirs = m.outline_lit_dirs;
    const auto lit_cell = [&](int x, int y) {
        const bool nb[4] = {sr.covered(x, y - 1), sr.covered(x - 1, y), sr.covered(x, y + 1), sr.covered(x + 1, y)};
        bool lit = false, shadow = false;
        for (int k = 0; k < 4; ++k)
            if (nb[k]) ((dirs >> k) & 1 ? lit : shadow) = true;
        return lit && !shadow;
    };
    const auto& lines = field.lines();
    // their boxes, grown by the reach that matters (radius 1/2 + outline):
    // a pixel outside a box is too far from that line to be drawn by it
    std::vector<std::array<double, 4>> lbox(lines.size());
    for (std::size_t li = 0; li < lines.size(); ++li) {
        const SkinField::Line& l = lines[li];
        const double g = 0.5 + ow_max + 1e-9;
        lbox[li] = {std::min(l.u[0], l.u[1]) - g, std::min(l.y[0], l.y[1]) - g, std::max(l.u[0], l.u[1]) + g,
                    std::max(l.y[0], l.y[1]) + g};
    }
    SkinSample smp;
    for (int Y = Y0; Y <= Y1; ++Y)
        for (int X = X0; X <= X1; ++X) {
            const double pu = (X + 0.5) / S - 0.5 - cv.ox - xc, py = (Y + 0.5) / S - 0.5 - cv.oy;
            double su, sy;
            rig_to_source(r, *rp, pu, py, su, sy);
            double d = field.distance(su, sy);
            // thin limbs: cones of radius 1/2
            int line = -1;
            for (std::size_t li = 0; li < lines.size(); ++li) {
                const std::array<double, 4>& bx = lbox[li];
                if (su < bx[0] || sy < bx[1] || su > bx[2] || sy > bx[3]) continue;
                const SkinField::Line& l = lines[li];
                const double vu = l.u[1] - l.u[0], vy = l.y[1] - l.y[0];
                const double len2 = vu * vu + vy * vy;
                double tt = len2 > 0 ? ((su - l.u[0]) * vu + (sy - l.y[0]) * vy) / len2 : 0.0;
                tt = std::clamp(tt, 0.0, 1.0);
                const double du = su - (l.u[0] + tt * vu), dv = sy - (l.y[0] + tt * vy);
                const double dl = std::sqrt(du * du + dv * dv) - 0.5;
                if (dl < d) {
                    d = dl;
                    line = static_cast<int>(li);
                }
            }
            if (d >= ow_max) continue;
            // the cell of this pixel (symmetric rounding)
            const int cx = round_u(su, m.width), cy = round_y(sy);
            if (d < 0) {
                field.sample(su, sy, smp);
                if (line >= 0) {
                    smp.mat = lines[line].mat;
                    smp.interior = false;
                }
                put_fill(X, Y, skin_color(m, smp, layer, sr.edges(cx, cy)));
            } else if (part.outline) {
                // the 1x outline cell this pixel belongs to: its own cell, or
                // (inside a covered cell) the uncovered neighbour it leans to
                int ox = cx, oy = cy;
                if (sr.covered(cx, cy)) {
                    // (mirror symmetric: no side is preferred on the centre line)
                    const double dx = su + xc - cx, dy = sy - cy;
                    const int ix = (dx > 0) - (dx < 0), iy = (dy > 0) - (dy < 0);
                    const bool vert = std::fabs(dy) >= std::fabs(dx);
                    const int cand[2][2] = {{vert ? cx : cx + ix, vert ? cy + iy : cy},
                                            {vert ? cx + ix : cx, vert ? cy : cy + iy}};
                    for (const auto& c : cand)
                        if ((c[0] != cx || c[1] != cy) && !sr.covered(c[0], c[1])) {
                            ox = c[0];
                            oy = c[1];
                            break;
                        }
                }
                const bool lit = !sr.covered(ox, oy) && lit_cell(ox, oy);
                put_outline(X, Y, lit ? part.outline_lit : part.outline_shadow, d);
            }
        }
}

void RasterHD::render(const SpriteModel& m, const FramePose& pose, const Canvas& cv, Image& out) const {
    const int S = std::max(1, spec_.scale);
    out.resize(cv.w * S, cv.h * S);
    const double xc = (m.width - 1) * 0.5;
    const double ow = spec_.outline;
    // --aa: the frame is drawn with hard edges as without it, recording each
    // pixel's best outline coverage and the colour of the faint ring just
    // outside the hard edge; afterwards only the silhouette's border pixels
    // get partial alpha. Seams between parts (inside the silhouette) stay
    // opaque.
    const bool aa = spec_.aa;
    const double ow_max = aa ? ow + 0.5 / S : ow;  // the ring reaches half a pixel further
    std::vector<float> cov;
    std::vector<uint32_t> ring;
    if (aa) {
        cov.assign(static_cast<std::size_t>(out.width) * out.height, 0.0f);
        ring.assign(cov.size(), 0u);
    }
    // a fill pixel, and an outline pixel at signed distance sdv
    const auto put_fill = [&](int X, int Y, uint32_t col) {
        out.set(X, Y, pose.flash ? m.flash_color(col, pose.flash) : col);
        if (aa) cov[static_cast<std::size_t>(Y) * out.width + X] = 1.0f;
    };
    const auto put_outline = [&](int X, int Y, uint32_t col, double sdv) {
        if (!aa) {
            out.set(X, Y, col);
            return;
        }
        const std::size_t k = static_cast<std::size_t>(Y) * out.width + X;
        const float a = static_cast<float>(std::clamp((ow - sdv) * S + 0.5, 0.0, 1.0));
        if (sdv < ow) {
            out.set(X, Y, col);
            cov[k] = std::max(cov[k], a);
        } else if (a > cov[k]) {
            cov[k] = a;
            ring[k] = col;
        }
    };
    // light direction for outline colours (top-left or top)
    const double lx = m.light == Light::Top ? 0.0 : -0.7071, ly = m.light == Light::Top ? -1.0 : -0.7071;

    std::vector<int> order(m.parts.size());
    for (std::size_t i = 0; i < order.size(); ++i) order[i] = static_cast<int>(i);
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return m.parts[a].z < m.parts[b].z; });

    for (int pi : order) {
        const Part& part = m.parts[pi];
        static const PartPose kIdentity;
        const PartPose& pp = pi < static_cast<int>(pose.parts.size()) ? pose.parts[pi] : kIdentity;
        if (!pp.visible) continue;
        const FieldDesc* field =
            pp.field >= 0 && pp.field < static_cast<int>(pose.fields.size()) ? &pose.fields[pp.field] : nullptr;
        const Affine2& t = pp.inv;

        // --- skeleton creatures: the flesh field per HD pixel
        if (part.kind == PartKind::Skin) {
            if (!m.rig.empty()) render_skin(m, pose, cv, part, out, put_fill, put_outline, ow_max);
            continue;
        }

        // --- appendages: evaluated analytically
        if (part.kind == PartKind::Chain) {
            if (part.chain < 0 || part.chain >= static_cast<int>(m.chains.size())) continue;
            const ChainDesc& c = m.chains[part.chain];
            ChainPose cp;
            for (int k = 0; k < 4; ++k) cp.angle[k] = c.rest[k];
            if (part.chain < static_cast<int>(pose.chains.size())) cp = pose.chains[part.chain];
            // joints (actual positions; right chains mirrored)
            const double sgn = c.side > 0 ? -1.0 : 1.0;
            double ju[5], jy[5];
            ju[0] = c.side > 0 ? -(c.root_u - cp.root_du) : c.root_u + cp.root_du;
            jy[0] = c.root_y + cp.root_dy;
            for (int k = 0; k < c.n; ++k) {
                const double l = c.len[k] * cp.len_scale[k];
                ju[k + 1] = ju[k] + sgn * l * detmath::cos_turns(cp.angle[k]);
                jy[k + 1] = jy[k] + l * detmath::sin_turns(cp.angle[k]);
            }
            double rmax = 0.5;
            for (int k = 0; k <= c.n; ++k) rmax = std::max(rmax, c.rad[k]);
            double u0 = 1e30, u1 = -1e30, y0 = 1e30, y1 = -1e30;
            for (int k = 0; k <= c.n; ++k) {
                u0 = std::min(u0, ju[k]);
                u1 = std::max(u1, ju[k]);
                y0 = std::min(y0, jy[k]);
                y1 = std::max(y1, jy[k]);
            }
            const double grow = rmax + ow + 1;
            const int X0 = std::max(0, static_cast<int>(std::floor((u0 - grow + xc + cv.ox + 0.5) * S)));
            const int X1 = std::min(out.width - 1, static_cast<int>(std::ceil((u1 + grow + xc + cv.ox + 0.5) * S)));
            const int Y0 = std::max(0, static_cast<int>(std::floor((y0 - grow + cv.oy + 0.5) * S)));
            const int Y1 = std::min(out.height - 1, static_cast<int>(std::ceil((y1 + grow + cv.oy + 0.5) * S)));
            const std::vector<uint32_t>& body = m.ramps.body;
            // classic-coloured creatures: the colours of the 1x cells (the
            // nearest one where the smooth outline reaches past them)
            std::vector<ChainCell> cells;
            std::vector<uint32_t> grid;
            int gx0 = 0, gy0 = 0, gw = 0, gh = 0;
            if (!m.smooth_shading) {
                rasterize_chain(m, c, cp, cells);
                if (!cells.empty()) {
                    int gx1 = cells[0].x, gy1 = cells[0].y;
                    gx0 = gx1;
                    gy0 = gy1;
                    for (const ChainCell& cc : cells) {
                        gx0 = std::min<int>(gx0, cc.x);
                        gx1 = std::max<int>(gx1, cc.x);
                        gy0 = std::min<int>(gy0, cc.y);
                        gy1 = std::max<int>(gy1, cc.y);
                    }
                    gw = gx1 - gx0 + 1;
                    gh = gy1 - gy0 + 1;
                    grid.assign(static_cast<std::size_t>(gw) * gh, 0u);
                    for (const ChainCell& cc : cells)
                        grid[static_cast<std::size_t>(cc.y - gy0) * gw + (cc.x - gx0)] = cc.rgba;
                }
            }
            const auto cell_col = [&](double u, double y) -> uint32_t {
                const int x0 = round_u(u, m.width), y0c = round_y(y);
                uint32_t best_col = 0;
                double best_d = 1e30;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) {
                        const int x = x0 + dx, yy = y0c + dy;
                        if (x < gx0 || yy < gy0 || x >= gx0 + gw || yy >= gy0 + gh) continue;
                        const uint32_t col = grid[static_cast<std::size_t>(yy - gy0) * gw + (x - gx0)];
                        if (!col) continue;
                        const double du = x - xc - u, dv = yy - y;
                        const double d2 = du * du + dv * dv;
                        if (d2 < best_d) {
                            best_d = d2;
                            best_col = col;
                        }
                    }
                return best_col;
            };
            for (int Y = Y0; Y <= Y1; ++Y)
                for (int X = X0; X <= X1; ++X) {
                    const double u = (X + 0.5) / S - 0.5 - cv.ox - xc, y = (Y + 0.5) / S - 0.5 - cv.oy;
                    double best = 1e30, nd = 0, along = 0;
                    double pu = 0, py = 0;
                    for (int k = 0; k < c.n; ++k) {
                        const double vu = ju[k + 1] - ju[k], vy = jy[k + 1] - jy[k];
                        const double len2 = vu * vu + vy * vy;
                        double tt = len2 > 0 ? ((u - ju[k]) * vu + (y - jy[k]) * vy) / len2 : 0;
                        tt = std::clamp(tt, 0.0, 1.0);
                        const double du = u - (ju[k] + tt * vu), dy = y - (jy[k] + tt * vy);
                        const double d = std::sqrt(du * du + dy * dy);
                        const double rr = std::max(0.45, c.rad[k] + (c.rad[k + 1] - c.rad[k]) * tt);
                        if (d - rr < best) {
                            best = d - rr;
                            nd = d / rr;
                            along = (k + tt) / c.n;
                            pu = d > 1e-9 ? du / d : 0;
                            py = d > 1e-9 ? dy / d : 0;
                        }
                    }
                    if (best >= ow_max) continue;
                    uint32_t col;
                    if (best < 0 && !m.smooth_shading) {
                        col = cell_col(u, y);
                        if (!col) continue;
                    } else if (best < 0) {
                        const double nz = std::sqrt(std::max(0.0, 1 - nd * nd));
                        const double ndl = pu * nd * lx * 0.8 + py * nd * ly * 0.8 + nz * 0.6;
                        const double sv = std::clamp(0.08 + 0.72 * std::max(0.0, (ndl + 0.3) / 1.3), 0.0, 1.0);
                        const bool tip = (c.kind == AppendageKind::Horn || c.kind == AppendageKind::Antenna) && along > 0.8;
                        const std::vector<uint32_t>& rr = tip ? m.ramps.accent : body;
                        if (rr.empty()) continue;
                        col = rr[std::clamp(static_cast<int>(std::floor((tip ? sv : sv * 0.85) * (rr.size() - 1) + 0.5)), 0,
                                            static_cast<int>(rr.size()) - 1)];
                    } else {
                        if (!part.outline) continue;
                        col = (pu * lx + py * ly) > 0.3 ? part.outline_lit : part.outline_shadow;
                        put_outline(X, Y, col, best);
                        continue;
                    }
                    put_fill(X, Y, col);
                }
            continue;
        }

        const PartRaster& r = parts_[pi];
        if (!r.valid) continue;
        const bool eye = part.eye >= 0 && part.eye < static_cast<int>(m.eyes.size());
        const EyeState es = eye && part.eye < static_cast<int>(pose.eyes.size()) ? pose.eyes[part.eye] : EyeState{};

        // forward-mapped bounding box of the part (in canvas cells)
        const double det = t.a * t.d - t.b * t.c;
        if (det == 0) continue;
        const double ia = t.d / det, ib = -t.b / det, ic = -t.c / det, id = t.a / det;
        double bx0 = 1e30, by0 = 1e30, bx1 = -1e30, by1 = -1e30;
        for (int k = 0; k < 4; ++k) {
            const double su = (k & 1 ? r.x0 + r.cw : r.x0 - 1.0) - xc - t.tx;
            const double sy = (k & 2 ? r.y0 + r.ch : r.y0 - 1.0) - t.ty;
            const double ou = ia * su + ib * sy, oy = ic * su + id * sy;
            bx0 = std::min(bx0, ou + xc);
            bx1 = std::max(bx1, ou + xc);
            by0 = std::min(by0, oy);
            by1 = std::max(by1, oy);
        }
        const double grow = field ? field->max_displacement() + 1 : 1;
        const int X0 = std::max(0, static_cast<int>(std::floor((bx0 - grow + cv.ox + 0.5) * S)));
        const int X1 = std::min(out.width - 1, static_cast<int>(std::ceil((bx1 + grow + cv.ox + 0.5) * S)));
        const int Y0 = std::max(0, static_cast<int>(std::floor((by0 - grow + cv.oy + 0.5) * S)));
        const int Y1 = std::min(out.height - 1, static_cast<int>(std::ceil((by1 + grow + cv.oy + 0.5) * S)));
        for (int Y = Y0; Y <= Y1; ++Y) {
            for (int X = X0; X <= X1; ++X) {
                // HD pixel centre in model cell coordinates
                const double pu = (X + 0.5) / S - 0.5 - cv.ox - xc;
                const double py = (Y + 0.5) / S - 0.5 - cv.oy;
                double qu = t.u(pu, py), qy = t.y(pu, py);
                if (field) {
                    double du, dy;
                    field->displacement(qu, qy, du, dy);
                    double su = qu - du, sy = qy - dy;
                    field->displacement(su, sy, du, dy);
                    qu -= du;
                    qy -= dy;
                }
                const double sx = qu + xc, sy = qy;
                const double sd = sample_sd(r, sx, sy);
                if (sd >= ow_max) continue;
                uint32_t col;
                if (sd < 0) {
                    col = eye ? eye_color_at(m.eyes[part.eye], m.width, sx, sy, es) : sample_col(r, sx, sy);
                    if (!col) col = sample_col(r, sx, sy);
                } else {
                    if (!part.outline) continue;
                    // outline: lit where the outward normal faces the light
                    const double gx = sample_sd(r, sx + 0.25, sy) - sample_sd(r, sx - 0.25, sy);
                    const double gy = sample_sd(r, sx, sy + 0.25) - sample_sd(r, sx, sy - 0.25);
                    const double gn = std::sqrt(gx * gx + gy * gy);
                    const bool lit = gn > 0 && (gx * lx + gy * ly) / gn > 0.3;
                    col = lit ? part.outline_lit : part.outline_shadow;
                    put_outline(X, Y, col, sd);
                    continue;
                }
                if (!col) continue;
                put_fill(X, Y, col);
            }
        }
    }
    if (!aa) return;
    // border pixels of the silhouette (a transparent 4-neighbour) take their
    // coverage as alpha; then the faint ring fills transparent pixels
    const int W = out.width, H = out.height;
    const auto clear = [&](int x, int y) { return x < 0 || y < 0 || x >= W || y >= H || out.pixel(x, y)[3] == 0; };
    std::vector<std::pair<std::size_t, float>> border;
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            if (clear(x, y)) continue;
            if (clear(x - 1, y) || clear(x + 1, y) || clear(x, y - 1) || clear(x, y + 1))
                border.emplace_back(static_cast<std::size_t>(y) * W + x, cov[static_cast<std::size_t>(y) * W + x]);
        }
    for (const auto& [k, a] : border) {
        uint8_t* p = out.rgba.data() + k * 4;
        p[3] = static_cast<uint8_t>(std::clamp(a, 0.0f, 1.0f) * p[3] + 0.5f);
    }
    for (std::size_t k = 0; k < ring.size(); ++k) {
        uint8_t* p = out.rgba.data() + k * 4;
        if (p[3] == 0 && ring[k]) {
            const uint32_t c = with_alpha(ring[k], cov[k]);
            std::memcpy(p, &c, 4);
        }
    }
}

}  // namespace spritegen
