#include "spritegen/raster_util.hpp"

#include <algorithm>
#include <cstdlib>

namespace spritegen {

void thin_polyline(const double* u, const double* y, int n, int width, std::vector<std::pair<int, int>>& out) {
    out.clear();
    std::vector<std::pair<int, int>> pts;
    for (int k = 0; k + 1 < n; ++k) {
        const double vu = u[k + 1] - u[k], vy = y[k + 1] - y[k];
        const int steps = std::max(1, static_cast<int>(std::ceil(std::max(std::fabs(vu), std::fabs(vy)) * 4)));
        for (int s = 0; s <= steps; ++s) {
            const double t = static_cast<double>(s) / steps;
            const int x = round_u(u[k] + t * vu, width);
            const int yy = round_y(y[k] + t * vy);
            if (pts.empty() || pts.back() != std::make_pair(x, yy)) pts.emplace_back(x, yy);
        }
    }
    // drop "L" corners so the line is one cell thick
    for (std::size_t i = 0; i < pts.size(); ++i) {
        if (i > 0 && i + 1 < pts.size() && !out.empty()) {
            const auto& a = out.back();
            const auto& b = pts[i + 1];
            const auto& p0 = pts[i];
            const bool orth_a = std::abs(a.first - p0.first) + std::abs(a.second - p0.second) == 1;
            const bool orth_b = std::abs(b.first - p0.first) + std::abs(b.second - p0.second) == 1;
            if (orth_a && orth_b && a.first != b.first && a.second != b.second) continue;
        }
        out.push_back(pts[i]);
    }
}

}  // namespace spritegen
