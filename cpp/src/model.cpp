#include "spritegen/model.hpp"

#include <algorithm>

#include "spritegen/image.hpp"

namespace spritegen {

void Part::reset() {
    std::vector<ModelCell> keep = std::move(cells);
    keep.clear();
    *this = Part{};
    cells = std::move(keep);
}

void SpriteModel::rebuild_labels() {
    label.assign(static_cast<std::size_t>(width) * height, -1);
    cell_rgba.assign(static_cast<std::size_t>(width) * height, 0);
    for (std::size_t i = 0; i < parts.size(); ++i) {
        const Part& p = parts[i];
        if (p.kind != PartKind::Body && p.kind != PartKind::Hole) continue;
        for (const ModelCell& c : p.cells)
            if (c.x >= 0 && c.y >= 0 && c.x < width && c.y < height) {
                label[static_cast<std::size_t>(c.y) * width + c.x] = static_cast<int16_t>(i);
                cell_rgba[static_cast<std::size_t>(c.y) * width + c.x] = c.rgba;
            }
    }
}

void SpriteModel::compute_relations() {
    main_body = -1;
    std::size_t best = 0;
    for (std::size_t i = 0; i < parts.size(); ++i) {
        Part& p = parts[i];
        p.box = Box{};
        double sx = 0, sy = 0;
        for (const ModelCell& c : p.cells) {
            if (p.box.empty()) {
                p.box = Box{c.x, c.y, c.x, c.y};
            } else {
                p.box.x0 = std::min<int>(p.box.x0, c.x);
                p.box.y0 = std::min<int>(p.box.y0, c.y);
                p.box.x1 = std::max<int>(p.box.x1, c.x);
                p.box.y1 = std::max<int>(p.box.y1, c.y);
            }
            sx += c.x;
            sy += c.y;
        }
        if (!p.cells.empty()) {
            p.centroid = Vec2{static_cast<float>(sx / p.cells.size()), static_cast<float>(sy / p.cells.size())};
        }
        p.pivot = p.centroid;
        if (p.kind == PartKind::Body && p.cells.size() > best) {
            best = p.cells.size();
            main_body = static_cast<int>(i);
        }
    }

    for (std::size_t i = 0; i < parts.size(); ++i) {
        Part& p = parts[i];
        if ((p.kind != PartKind::Body && p.kind != PartKind::Hole) || p.cells.empty()) continue;
        // twin: the part owning the mirror image of the first cell, if sizes match
        const ModelCell& c = p.cells.front();
        const int j = label_at(width - 1 - c.x, c.y);
        p.twin = (j >= 0 && parts[j].kind == p.kind && parts[j].cells.size() == p.cells.size())
                     ? static_cast<int16_t>(j)
                     : static_cast<int16_t>(-1);

        if (p.kind == PartKind::Hole) {
            // parent: the body part sharing the most 4-neighbours with the hole
            std::vector<int> count(parts.size(), 0);
            for (const ModelCell& h : p.cells) {
                const int nb[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                for (const auto& d : nb) {
                    const int k = label_at(h.x + d[0], h.y + d[1]);
                    if (k >= 0 && parts[k].kind == PartKind::Body) ++count[k];
                }
            }
            int bestk = main_body, bestc = 0;
            for (std::size_t k = 0; k < count.size(); ++k)
                if (count[k] > bestc) {
                    bestc = count[k];
                    bestk = static_cast<int>(k);
                }
            p.parent = static_cast<int16_t>(bestk);
        }
    }

    if (main_body >= 0) {
        Part& mb = parts[main_body];
        mb.pivot = Vec2{(width - 1) * 0.5f, mb.box.y1 + 0.5f};
    }
}

void SpriteModel::palette(std::vector<uint32_t>& out) const {
    out.clear();
    for (const Part& p : parts) {
        for (const ModelCell& c : p.cells) out.push_back(c.rgba);
        if (p.outline) {
            out.push_back(p.outline_lit);
            out.push_back(p.outline_shadow);
        }
    }
    // every ramp shade (HD shading and appendages can use any of them)
    for (const std::vector<uint32_t>* r : {&ramps.body, &ramps.belly, &ramps.accent, &ramps.hole, &ramps.keratin})
        out.insert(out.end(), r->begin(), r->end());
    if (!ramps.body.empty())
        for (uint32_t c : {ramps.sclera, ramps.pupil, ramps.glint}) out.push_back(c);
    for (const EyeDesc& e : eyes)
        for (uint32_t c : {e.sclera, e.sclera_shadow, e.iris, e.iris_dark, e.pupil, e.glint, e.lid, e.lash})
            out.push_back(c);
    // skeleton creatures: the two classic palettes their skin is coloured with
    out.insert(out.end(), rig.tex.palette.begin(), rig.tex.palette.end());
    out.insert(out.end(), rig.tex.accent.begin(), rig.tex.accent.end());
    // appendages of classic-coloured creatures: the same two palettes
    if (!chains.empty() && !smooth_shading) {
        for (const Color& c : classic.scheme) out.push_back(pack_rgba8(c));
        for (const Color& c : classic.eye_scheme) out.push_back(pack_rgba8(c));
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
}

uint32_t SpriteModel::flash_color(uint32_t rgba, int flash) const {
    if (flash == 1) return ramps.body.empty() ? 0xFFFFFFFFu : ramps.glint;
    if (flash == 2 && !ramps.accent.empty()) {
        const uint32_t r = rgba & 0xFF, g = (rgba >> 8) & 0xFF, b = (rgba >> 16) & 0xFF;
        const uint32_t luma = (r * 77 + g * 150 + b * 29) >> 8;
        const std::size_t n = ramps.accent.size();
        return ramps.accent[std::min<std::size_t>(n - 1, (luma * (n - 1) + 127) / 255)];
    }
    return rgba;
}

}  // namespace spritegen
