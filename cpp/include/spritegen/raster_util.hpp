// Small rasterization helpers shared by the 1x renderer, the appendage
// rasterizer and the skeleton creatures.
#pragma once

#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

namespace spritegen {

// Column of the cell nearest to the position u, measured from the sprite's
// mirror axis ((width - 1) / 2). Rounds symmetrically, so mirrored positions
// pick mirrored columns: round_u(-u, w) == w - 1 - round_u(u, w) for u != 0.
inline int round_u(double u, int width) {
    const double au = std::fabs(u);
    if (width % 2) {  // the axis is a cell centre
        const int k = static_cast<int>(std::floor(au + 0.5));
        const int c = (width - 1) / 2;
        return u < 0 ? c - k : c + k;
    }
    // the axis lies between two cells
    const int k = static_cast<int>(std::floor(au));
    return u < 0 ? width / 2 - 1 - k : width / 2 + k;
}

// Row of the cell nearest to y.
inline int round_y(double y) { return static_cast<int>(std::floor(y + 0.5)); }

// Cells (column, row) of a one-cell-thick polyline through the n points
// (u[i], y[i]), u measured from the mirror axis. Each segment is sampled four
// times per cell and rounded with round_u / round_y; "L" corners are dropped
// so the line never doubles up. The cells are in order along the line.
void thin_polyline(const double* u, const double* y, int n, int width, std::vector<std::pair<int, int>>& out);

}  // namespace spritegen
