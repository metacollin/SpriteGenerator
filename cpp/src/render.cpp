#include "spritegen/render.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "spritegen/anatomy.hpp"
#include "spritegen/eyes.hpp"

namespace spritegen {

namespace {

// Source column for a mapped position du (relative to the mirror axis),
// rounding symmetrically so that mirrored output cells pick mirrored sources.
inline int round_x(double dx, int width) {
    const double adx = std::fabs(dx);
    if (width % 2) {  // the axis is a cell centre
        const int k = static_cast<int>(std::floor(adx + 0.5));
        const int c = (width - 1) / 2;
        return dx < 0 ? c - k : c + k;
    }
    // the axis lies between two cells
    const int k = static_cast<int>(std::floor(adx));
    return dx < 0 ? width / 2 - 1 - k : width / 2 + k;
}

}  // namespace

uint32_t Raster1x::next_stamp(std::size_t canvas_size) {
    if (stamp_.size() != canvas_size || generation_ == UINT32_MAX) {
        stamp_.assign(canvas_size, 0);
        generation_ = 0;
    }
    return ++generation_;
}

void Raster1x::render_still(const SpriteModel& m, Image& out) {
    identity_.parts.assign(m.parts.size(), PartPose{});
    Canvas c;
    c.w = m.width + 2;
    c.h = m.height + 2;
    render(m, identity_, c, out);
}

void Raster1x::render(const SpriteModel& m, const FramePose& pose, const Canvas& cv, Image& out) {
    out.resize(cv.w, cv.h);
    uint8_t* px = out.rgba.data();
    const std::size_t csize = static_cast<std::size_t>(cv.w) * cv.h;

    order_.resize(m.parts.size());
    for (std::size_t i = 0; i < order_.size(); ++i) order_[i] = static_cast<int>(i);
    std::stable_sort(order_.begin(), order_.end(), [&](int a, int b) { return m.parts[a].z < m.parts[b].z; });

    for (int i : order_) {
        const Part& part = m.parts[i];
        static const PartPose kIdentity;
        const PartPose& pp = i < static_cast<int>(pose.parts.size()) ? pose.parts[i] : kIdentity;
        const bool chain = part.kind == PartKind::Chain && part.chain >= 0 && part.chain < static_cast<int>(m.chains.size());
        if (!pp.visible || (part.cells.empty() && !chain)) continue;
        const uint32_t stamp = next_stamp(csize);
        cur_.clear();
        auto put = [&](int x, int y, uint32_t rgba) {  // x, y: canvas pixel
            if (x < 0 || y < 0 || x >= cv.w || y >= cv.h) return;
            const uint32_t k = static_cast<uint32_t>(y) * cv.w + x;
            if (stamp_[k] == stamp) return;
            stamp_[k] = stamp;
            cur_.push_back(Px{k, rgba});
        };

        if (chain) {
            // appendages are rasterized from their pose every frame
            ChainPose rest;
            const ChainDesc& cd = m.chains[part.chain];
            for (int k = 0; k < 4; ++k) rest.angle[k] = cd.rest[k];
            const ChainPose& cp = part.chain < static_cast<int>(pose.chains.size()) ? pose.chains[part.chain] : rest;
            rasterize_chain(m, cd, cp, chain_cells_);
            for (const ChainCell& c : chain_cells_) put(c.x + cv.ox, c.y + cv.oy, c.rgba);
        } else {
        // Eyes are recoloured for the frame's blink / gaze state. Parts that
        // are not in the label grid (wings, chains) use their own cells.
        const bool eye = part.eye >= 0 && part.eye < static_cast<int>(pose.eyes.size());
        const bool local = eye || part.kind == PartKind::Wing || part.kind == PartKind::Chain;
        if (eye) eye_colors(m, m.eyes[part.eye], pose.eyes[part.eye], eye_cols_);
        if (local) {
            eye_grid_.assign(static_cast<std::size_t>(part.box.w()) * part.box.h(), 0);
            for (std::size_t k = 0; k < part.cells.size(); ++k)
                eye_grid_[static_cast<std::size_t>(part.cells[k].y - part.box.y0) * part.box.w() +
                          (part.cells[k].x - part.box.x0)] = eye ? eye_cols_[k] : part.cells[k].rgba;
        }
        // colour of source cell (sx, sy) if it belongs to this part, else 0
        const auto source = [&](int sx, int sy) -> uint32_t {
            if (local) {
                if (sx < part.box.x0 || sy < part.box.y0 || sx > part.box.x1 || sy > part.box.y1) return 0;
                return eye_grid_[static_cast<std::size_t>(sy - part.box.y0) * part.box.w() + (sx - part.box.x0)];
            }
            return m.label_at(sx, sy) == i ? m.rgba_at(sx, sy) : 0;
        };
        const FieldDesc* field =
            pp.field >= 0 && pp.field < static_cast<int>(pose.fields.size()) ? &pose.fields[pp.field] : nullptr;

        const Affine2& t = pp.inv;
        if (!field && t.linear_identity() && t.tx == std::floor(t.tx)) {
            // translation by whole cells horizontally: a plain shift
            const int sx = static_cast<int>(t.tx);
            const int sy = static_cast<int>(std::floor(t.ty + 0.5));
            for (std::size_t k = 0; k < part.cells.size(); ++k) {
                const ModelCell& c = part.cells[k];
                put(c.x - sx + cv.ox, c.y - sy + cv.oy, eye ? eye_cols_[k] : c.rgba);
            }
        } else {
            // inverse mapping over the forward-mapped bounding box
            const double det = t.a * t.d - t.b * t.c;
            if (det == 0) continue;
            const double ia = t.d / det, ib = -t.b / det, ic = -t.c / det, id = t.a / det;
            double x0 = 1e30, y0 = 1e30, x1 = -1e30, y1 = -1e30;
            const double xc = (m.width - 1) * 0.5;
            for (int k = 0; k < 4; ++k) {
                const double sxp = (k & 1 ? part.box.x1 + 1.0 : part.box.x0 - 1.0) - xc - t.tx;
                const double syp = (k & 2 ? part.box.y1 + 1.0 : part.box.y0 - 1.0) - t.ty;
                const double ox = ia * sxp + ib * syp + xc, oy = ic * sxp + id * syp;
                x0 = std::min(x0, ox);
                y0 = std::min(y0, oy);
                x1 = std::max(x1, ox);
                y1 = std::max(y1, oy);
            }
            const int grow = field ? static_cast<int>(std::ceil(field->max_displacement())) + 1 : 0;
            const int ox0 = std::max(static_cast<int>(std::floor(x0)) - 1 - grow, -cv.ox);
            const int oy0 = std::max(static_cast<int>(std::floor(y0)) - 1 - grow, -cv.oy);
            const int ox1 = std::min(static_cast<int>(std::ceil(x1)) + 1 + grow, cv.w - 1 - cv.ox);
            const int oy1 = std::min(static_cast<int>(std::ceil(y1)) + 1 + grow, cv.h - 1 - cv.oy);
            for (int oy = oy0; oy <= oy1; ++oy) {
                for (int ox = ox0; ox <= ox1; ++ox) {
                    const double pu = ox - xc;  // exact (integer or half-integer)
                    double qu = t.u(pu, oy), qy = t.y(pu, oy);
                    if (field) {
                        // find the source point the field moves onto this cell
                        double du, dy;
                        field->displacement(qu, qy, du, dy);
                        double su = qu - du, sy2 = qy - dy;
                        field->displacement(su, sy2, du, dy);
                        su = qu - du;
                        sy2 = qy - dy;
                        qu = su;
                        qy = sy2;
                    }
                    const int sx = round_x(qu, m.width);
                    const int sy = static_cast<int>(std::floor(qy + 0.5));
                    const uint32_t col = source(sx, sy);
                    if (!col) continue;
                    put(ox + cv.ox, oy + cv.oy, col);
                }
            }
        }

        }  // not a chain

        if (part.outline) {
            // Outline cells facing the light (m.outline_lit_dirs) get the lit
            // colour; where both apply, the shadow colour wins (second pass).
            const bool two = part.outline_lit != part.outline_shadow;
            for (int pass = two ? 0 : 1; pass < 2; ++pass) {
                for (const Px& p : cur_) {
                    const int x = static_cast<int>(p.idx % cv.w), y = static_cast<int>(p.idx / cv.w);
                    // down, right, up, left of the cell
                    const int nx[4] = {x, x + 1, x, x - 1}, ny[4] = {y + 1, y, y - 1, y};
                    for (int k = 0; k < 4; ++k) {
                        const bool lit = two && ((m.outline_lit_dirs >> k) & 1);
                        if (two && lit != (pass == 0)) continue;
                        if (nx[k] < 0 || ny[k] < 0 || nx[k] >= cv.w || ny[k] >= cv.h) continue;
                        const std::size_t n = static_cast<std::size_t>(ny[k]) * cv.w + nx[k];
                        if (stamp_[n] == stamp) continue;
                        const uint32_t col = lit ? part.outline_lit : part.outline_shadow;
                        std::memcpy(px + n * 4, &col, 4);
                    }
                }
            }
        }
        for (const Px& p : cur_) std::memcpy(px + static_cast<std::size_t>(p.idx) * 4, &p.rgba, 4);
    }
}

}  // namespace spritegen
