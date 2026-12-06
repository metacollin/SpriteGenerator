#include "spritegen/eyes.hpp"

#include <algorithm>
#include <cmath>

#include "spritegen/features.hpp"
#include "spritegen/model.hpp"
#include "spritegen/palette.hpp"
#include "spritegen/rng.hpp"
#include "spritegen/shading.hpp"

namespace spritegen {

namespace {

uint32_t ramp_at(const std::vector<uint32_t>& r, double t) {
    if (r.empty()) return 0xFF000000u;
    const int i = std::clamp(static_cast<int>(std::lround(t * (r.size() - 1))), 0, static_cast<int>(r.size()) - 1);
    return r[i];
}

}  // namespace

void init_eye_colors(const Ramps& R, EyeDesc& e) {
    const OkLch base = R.base;
    e.sclera = lch_to_rgba(OkLch{0.94, 0.015, base.h});
    e.sclera_shadow = lch_to_rgba(OkLch{0.80, 0.02, base.h});
    e.iris = ramp_at(R.accent, 0.75);
    e.iris_dark = ramp_at(R.accent, 0.45);
    e.pupil = lch_to_rgba(OkLch{0.12, 0.02, 280.0 / 360.0});
    e.glint = 0xFFFFFFFFu;
    e.lid = ramp_at(R.body, 0.35);
    e.lash = ramp_at(R.body, 0.0);
}

namespace {

void describe(SpriteModel& m, int part, const Features& f, EyeDesc& e) {
    const Part& p = m.parts[part];
    e.part = part;
    e.area = static_cast<int>(p.cells.size());
    // integer sums relative to the mirror axis: a mirrored eye gets exactly
    // the mirrored centre
    int64_t su2 = 0, sy = 0;
    for (const ModelCell& c : p.cells) {
        su2 += 2 * c.x - (m.width - 1);
        sy += c.y;
    }
    e.cx = (m.width - 1) * 0.5 + static_cast<double>(su2) / (2.0 * e.area);
    e.cy = static_cast<double>(sy) / e.area;
    e.r = static_cast<float>(std::sqrt(e.area / 3.141592653589793));
    e.y_top = p.box.y0;
    e.y_bot = p.box.y1;
    e.detail = e.area <= 3 ? 0 : (e.area <= 8 ? 1 : 2);
    e.glint_dx = f.light == Light::Top ? 0.0f : -0.4f;
    e.glint_dy = -0.4f;
    init_eye_colors(m.ramps, e);
}

// Orders cells by distance to a point; ties are broken by distance to the
// sprite's mirror axis and then by y, so mirrored eyes pick mirrored cells.
struct CellRank {
    double d, axis;
    int y, idx;
};

}  // namespace

void eye_colors(const SpriteModel& m, const EyeDesc& e, const EyeState& s, std::vector<uint32_t>& out) {
    eye_colors(e, m.width, m.parts[e.part].cells, s, out);
}

void eye_colors(const EyeDesc& e, int width, std::span<const ModelCell> cells, const EyeState& s,
                std::vector<uint32_t>& out) {
    const std::size_t n = cells.size();
    out.assign(n, e.sclera);
    const double xmid = (width - 1) * 0.5;
    const double ri = 0.6 * e.r;
    const double reach = std::max(0.0, e.r - ri - 0.25);
    // x relative to the mirror axis keeps mirrored eyes exactly mirrored
    const double icx = (e.cx - xmid) + s.gx * reach, icy = e.cy + s.gy * reach;

    if (e.detail <= 1) {
        // the k cells nearest to the iris centre form the pupil
        std::vector<CellRank> rank(n);
        for (std::size_t i = 0; i < n; ++i) {
            const double dx = (cells[i].x - xmid) - icx, dy = cells[i].y - icy;
            rank[i] = CellRank{dx * dx + dy * dy, std::fabs(cells[i].x - xmid), cells[i].y, static_cast<int>(i)};
        }
        std::sort(rank.begin(), rank.end(), [](const CellRank& a, const CellRank& b) {
            if (a.d != b.d) return a.d < b.d;
            if (a.axis != b.axis) return a.axis < b.axis;
            return a.y < b.y;
        });
        if (e.detail == 0) {
            out.assign(n, e.pupil);  // bead eye
        } else {
            const std::size_t k = e.area <= 5 ? 1 : 2;
            for (std::size_t i = 0; i < k && i < n; ++i) out[rank[i].idx] = e.pupil;
            if (e.area >= 6 && n > 1) {
                // glint: the pupil cell closest to the light direction
                int best = rank[0].idx;
                double bd = 1e30;
                for (std::size_t i = 0; i < k; ++i) {
                    const ModelCell& c = cells[rank[i].idx];
                    const double d = e.glint_dx * ((c.x - xmid) - icx) + e.glint_dy * (c.y - icy);
                    if (-d < bd) {
                        bd = -d;
                        best = rank[i].idx;
                    }
                }
                if (k > 1) out[best] = e.glint;
            }
        }
    } else {
        const double rp = std::max(0.5, 0.3 * e.r);
        const double gx = icx + e.glint_dx * ri, gy = icy + e.glint_dy * ri;
        for (std::size_t i = 0; i < n; ++i) {
            const ModelCell& c = cells[i];
            const double dx = (c.x - xmid) - icx, dy = c.y - icy;
            const double d2 = dx * dx + dy * dy;
            uint32_t col = e.sclera;
            if (d2 <= ri * ri) col = dy > 0.25 ? e.iris_dark : e.iris;
            if (d2 <= rp * rp) col = e.pupil;
            const double gdx = (c.x - xmid) - gx, gdy = c.y - gy;
            if (gdx * gdx + gdy * gdy <= 0.3) col = e.glint;
            out[i] = col;
        }
        for (std::size_t i = 0; i < n; ++i)
            if (cells[i].y == e.y_top && out[i] == e.sclera) out[i] = e.sclera_shadow;  // lid shadow
    }

    // blinking: the lid closes from the top
    if (s.closure > 0) {
        const int h = e.y_bot - e.y_top + 1;
        if (s.closure >= 0.85f) {
            const int lash_row = e.y_top + h / 2;
            for (std::size_t i = 0; i < n; ++i) out[i] = cells[i].y == lash_row ? e.lash : e.lid;
        } else {
            const double edge = e.y_top + s.closure * h;
            for (std::size_t i = 0; i < n; ++i) {
                const int y = cells[i].y;
                if (y + 1 <= edge)
                    out[i] = e.lid;
                else if (y < edge + 1)
                    out[i] = e.lash;
            }
        }
    }
}

uint32_t eye_color_at(const EyeDesc& e, int width, double x, double y, const EyeState& s) {
    const double xmid = (width - 1) * 0.5;
    const double h = e.y_bot - e.y_top + 1;
    // blinking: the lid comes down from the top
    if (s.closure > 0) {
        const double top = e.y_top - 0.5;
        if (s.closure >= 0.85f) {
            const double lash = top + 0.5 * h;
            return std::fabs(y - lash) < 0.35 ? e.lash : e.lid;
        }
        const double edge = top + s.closure * h;
        if (y < edge - 0.35) return e.lid;
        if (y < edge + 0.35) return e.lash;
    }
    const double ri = 0.6 * e.r;
    const double reach = std::max(0.0, e.r - ri - 0.25);
    const double icu = (e.cx - xmid) + s.gx * reach, icy = e.cy + s.gy * reach;
    const double du = (x - xmid) - icu, dy = y - icy;
    const double d2 = du * du + dy * dy;
    const double gu = icu + e.glint_dx * std::max(ri, 0.6), gy = icy + e.glint_dy * std::max(ri, 0.6);
    const double g2 = ((x - xmid) - gu) * ((x - xmid) - gu) + (y - gy) * (y - gy);
    const double glint_r = std::max(0.22, 0.18 * e.r);
    if (e.area <= 3) {  // bead eye with a glint
        if (g2 <= glint_r * glint_r) return e.glint;
        return e.pupil;
    }
    uint32_t col = e.sclera;
    if (y < e.y_top + 0.1) col = e.sclera_shadow;  // shadow of the lid
    if (d2 <= ri * ri) col = dy > 0.25 * ri ? e.iris_dark : e.iris;
    const double rp = std::max(0.4, 0.3 * e.r);
    if (d2 <= rp * rp) col = e.pupil;
    if (g2 <= glint_r * glint_r) col = e.glint;
    return col;
}

void remove_classic_pupils(SpriteModel& m) {
    for (Part& p : m.parts) {
        if (p.kind != PartKind::Hole) continue;
        uint32_t plain = 0;
        bool have = false;
        for (const ModelCell& c : p.cells)
            if (!(c.flags & ModelCell::kClassicPupil)) {
                plain = c.rgba;
                have = true;
                break;
            }
        for (ModelCell& c : p.cells)
            if (c.flags & ModelCell::kClassicPupil) {
                if (have) c.rgba = plain;
                c.flags &= static_cast<uint8_t>(~ModelCell::kClassicPupil);
            }
    }
}

void apply_eyes(SpriteModel& m, const Features& f) {
    if (m.ramps.body.empty()) build_ramps(m, f, m.ramps);
    m.eyes.clear();
    if (m.main_body < 0) return;
    const int W = m.width;
    const double xmid = (W - 1) * 0.5;
    const Part& mb = m.parts[m.main_body];

    // 1. classify existing holes
    struct Cand {
        int part;
        double cy;
        int area;
    };
    std::vector<Cand> cands;
    for (int i = 0; i < static_cast<int>(m.parts.size()); ++i) {
        Part& p = m.parts[i];
        if (p.kind != PartKind::Hole || p.cells.empty()) continue;
        const int A = static_cast<int>(p.cells.size());
        const int bw = p.box.w(), bh = p.box.h();
        const double aspect = static_cast<double>(std::max(bw, bh)) / std::min(bw, bh);
        const double fill = static_cast<double>(A) / (bw * bh);
        const Part& par = m.parts[p.parent >= 0 ? p.parent : m.main_body];
        const double rel_y = (p.centroid.y - par.box.y0 + 0.5) / std::max(1, par.box.h());
        const bool big_parent = par.cells.size() * 100 >= mb.cells.size() * 15;
        if (A <= 40 && aspect <= 2.5 && fill >= 0.45 && rel_y <= 0.6 && big_parent) {
            cands.push_back(Cand{i, p.centroid.y, A});
        } else if (p.twin == i && bw >= 2 * bh && bw >= 3 && rel_y >= 0.5) {
            p.role = HoleRole::Mouth;
        }
    }
    // highest first, then bigger; keep twins together
    std::sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) {
        if (a.cy != b.cy) return a.cy < b.cy;
        if (a.area != b.area) return a.area > b.area;
        return a.part < b.part;
    });
    std::vector<int> chosen;
    for (const Cand& c : cands) {
        if (chosen.size() >= 4) break;
        if (std::find(chosen.begin(), chosen.end(), c.part) != chosen.end()) continue;
        const int twin = m.parts[c.part].twin;
        if (twin >= 0 && twin != c.part) {
            if (chosen.size() + 2 > 4) continue;
            chosen.push_back(c.part);
            chosen.push_back(twin);
        } else {
            chosen.push_back(c.part);
        }
    }

    // 2. no usable hole: carve sockets into the head of the main body
    if (chosen.empty() && mb.box.w() >= 6 && mb.box.h() >= 6) {
        FeatureRng rng(m.seed, salt("eyes"));
        const double u = rng.uniform();
        const int want = u < 0.70 ? 2 : (u < 0.85 ? 1 : (u < 0.95 ? 3 : 4));
        // distance to the outside of the main body
        const int ox = mb.box.x0 - 2, oy = mb.box.y0 - 2, gw = mb.box.w() + 4, gh = mb.box.h() + 4;
        std::vector<uint8_t> inside(static_cast<std::size_t>(gw) * gh, 0);
        for (const ModelCell& c : mb.cells) inside[static_cast<std::size_t>(c.y - oy) * gw + (c.x - ox)] = 1;
        std::vector<double> d2;
        edt_squared(inside, gw, gh, d2);
        const auto dist = [&](int x, int y) {
            if (x < ox || y < oy || x >= ox + gw || y >= oy + gh) return 0.0;
            return std::sqrt(d2[static_cast<std::size_t>(y - oy) * gw + (x - ox)]);
        };
        const int body_ref = std::min(mb.box.w(), mb.box.h());
        std::vector<std::vector<std::pair<int, int>>> discs;  // cells of each chosen socket
        // the requested layout first, then simpler ones; big sockets first
        const int layouts[3] = {want, 2, 1};
        const int re0 = std::clamp(static_cast<int>(std::lround(0.07 * body_ref)), 1, 4);
        for (int li = 0; li < 3 && discs.empty(); ++li) {
            const int layout = layouts[li];
            for (int re = re0; re >= 1 && discs.empty(); --re) {
                for (double band : {0.45, 0.65}) {
                    if (!discs.empty()) break;
                    const int head_y = mb.box.y0 + static_cast<int>(band * mb.box.h());
                    struct Spot {
                        double x, y, score;
                    };
                    std::vector<Spot> pairs, centres;
                    for (const ModelCell& c : mb.cells) {
                        if (c.y > head_y || dist(c.x, c.y) < re + 1) continue;
                        const double rel_y = static_cast<double>(c.y - mb.box.y0) / std::max(1, mb.box.h());
                        FeatureRng cr = rng.fork(static_cast<uint64_t>(c.y) * 4096 + m.classic.col_x[c.x]);
                        const double score =
                            std::min(dist(c.x, c.y), re + 4.0) + 0.5 * (1 - rel_y) + 0.3 * cr.uniform();
                        if (c.x < xmid && xmid - c.x >= re + 1)
                            pairs.push_back(Spot{static_cast<double>(c.x), c.y + 0.0, score});
                        if (std::fabs(c.x - xmid) <= 0.5) centres.push_back(Spot{xmid, c.y + 0.0, score});
                    }
                    const auto better = [](const Spot& a, const Spot& b) {
                        if (a.score != b.score) return a.score > b.score;
                        if (a.y != b.y) return a.y < b.y;
                        return a.x < b.x;
                    };
                    std::sort(pairs.begin(), pairs.end(), better);
                    std::sort(centres.begin(), centres.end(), better);
                    std::vector<Spot> picks;  // spots on the left half or on the axis
                    const auto far_enough = [&](const Spot& s) {
                        const double gap = (2.0 * re + 2) * (2.0 * re + 2);
                        for (const Spot& o : picks) {
                            const double dy = s.y - o.y;
                            const double dx = s.x - o.x, ex = s.x - (2 * xmid - o.x);
                            if (dx * dx + dy * dy < gap || ex * ex + dy * dy < gap) return false;
                        }
                        return true;
                    };
                    const int npairs = layout == 1 ? 0 : (layout == 4 ? 2 : 1);
                    const bool centre = layout == 1 || layout == 3;
                    for (const Spot& s : pairs) {
                        if (static_cast<int>(picks.size()) >= npairs) break;
                        if (far_enough(s)) picks.push_back(s);
                    }
                    if (static_cast<int>(picks.size()) < npairs) continue;
                    if (centre) {
                        bool ok = false;
                        for (const Spot& s : centres)
                            if (far_enough(s)) {
                                picks.push_back(s);
                                ok = true;
                                break;
                            }
                        if (!ok) continue;
                    }
                    if (picks.empty()) continue;
                    // rasterize discs (and their mirror images)
                    for (const Spot& s : picks) {
                        for (int mirror = 0; mirror < (std::fabs(s.x - xmid) < 0.75 ? 1 : 2); ++mirror) {
                            const double cx = mirror ? 2 * xmid - s.x : s.x;
                            std::vector<std::pair<int, int>> cells;
                            for (const ModelCell& c : mb.cells) {
                                const double dx = c.x - cx, dy = c.y - s.y;
                                if (dx * dx + dy * dy <= (re + 0.25) * (re + 0.25)) cells.emplace_back(c.x, c.y);
                            }
                            if (!cells.empty()) discs.push_back(std::move(cells));
                        }
                    }
                }
            }
        }
        // move the disc cells out of the main body into new hole parts
        for (const auto& disc : discs) {
            Part eye;
            eye.kind = PartKind::Hole;
            eye.role = HoleRole::Eye;
            eye.outline = m.outline;
            eye.parent = static_cast<int16_t>(m.main_body);
            eye.lifetime = m.parts[m.main_body].lifetime;
            eye.outline_lit = eye.outline_shadow = m.parts[m.main_body].outline_shadow;
            std::vector<ModelCell>& host = m.parts[m.main_body].cells;
            for (const auto& [x, y] : disc) {
                const auto it = std::find_if(host.begin(), host.end(),
                                             [&](const ModelCell& c) { return c.x == x && c.y == y; });
                if (it == host.end()) continue;
                eye.cells.push_back(*it);
                host.erase(it);
            }
            if (!eye.cells.empty()) {
                chosen.push_back(static_cast<int>(m.parts.size()));
                m.parts.push_back(std::move(eye));
            }
        }
        m.rebuild_labels();
        m.compute_relations();
    }

    // 3. describe and colour the eyes
    for (int pi : chosen) {
        Part& p = m.parts[pi];
        p.role = HoleRole::Eye;
        p.eye = static_cast<int16_t>(m.eyes.size());
        EyeDesc e;
        describe(m, pi, f, e);
        m.eyes.push_back(e);
        std::vector<uint32_t> cols;
        eye_colors(m, e, EyeState{}, cols);
        for (std::size_t k = 0; k < cols.size(); ++k) {
            p.cells[k].rgba = cols[k];
            p.cells[k].flags &= static_cast<uint8_t>(~ModelCell::kClassicPupil);
        }
    }
    // mouths: dark inside, sometimes with two fangs
    FeatureRng mouth_rng(m.seed, salt("mouth"));
    const bool fangs = mouth_rng.chance(0.3);
    for (Part& p : m.parts) {
        if (p.role != HoleRole::Mouth) continue;
        for (ModelCell& c : p.cells) {
            c.rgba = m.ramps.hole.empty() ? 0xFF101018u : m.ramps.hole[0];
            if (fangs && c.y == p.box.y0 && std::fabs(std::fabs(c.x - xmid) - 1.0) < 0.6)
                c.rgba = lch_to_rgba(OkLch{0.92, 0.02, m.ramps.base.h});
        }
    }
}

}  // namespace spritegen
