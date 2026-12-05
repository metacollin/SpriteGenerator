#include "spritegen/upscale.hpp"

#include <cstring>
#include <utility>
#include <vector>

namespace spritegen {

namespace {

// The source with a border of transparent pixels, so the filters can read
// neighbours (up to 3 away) without bounds checks.
struct Padded {
    static constexpr int kPad = 3;
    int pitch = 0;
    std::vector<uint32_t> px;
    explicit Padded(const Image& img) {
        pitch = img.width + 2 * kPad;
        px.assign(static_cast<std::size_t>(pitch) * (img.height + 2 * kPad), 0u);
        for (int y = 0; y < img.height; ++y)
            std::memcpy(&px[static_cast<std::size_t>(y + kPad) * pitch + kPad], img.pixel(0, y),
                        static_cast<std::size_t>(img.width) * 4);
    }
    const uint32_t* at(int x, int y) const { return &px[static_cast<std::size_t>(y + kPad) * pitch + x + kPad]; }
};

inline uint32_t* out_row(Image& dst, int y) { return reinterpret_cast<uint32_t*>(dst.pixel(0, y)); }

}  // namespace

const char* filter_name(Filter f) {
    switch (f) {
        case Filter::Nearest: return "nearest";
        case Filter::Epx: return "epx";
        case Filter::Scale3x: return "scale3x";
        case Filter::Mmpx: return "mmpx";
        case Filter::Hd: return "hd";
    }
    return "?";
}

bool parse_filter(const std::string& s, Filter& out) {
    for (Filter f : {Filter::Nearest, Filter::Epx, Filter::Scale3x, Filter::Mmpx, Filter::Hd})
        if (s == filter_name(f)) {
            out = f;
            return true;
        }
    if (s == "scale2x") {
        out = Filter::Epx;
        return true;
    }
    return false;
}

void scale2x(const Image& src, Image& dst) {
    const Padded pad(src);
    const int P = pad.pitch;
    dst.resize(src.width * 2, src.height * 2);
    for (int y = 0; y < src.height; ++y) {
        const uint32_t* c = pad.at(0, y);
        uint32_t* o0 = out_row(dst, 2 * y);
        uint32_t* o1 = out_row(dst, 2 * y + 1);
        for (int x = 0; x < src.width; ++x, ++c) {
            const uint32_t B = c[-P], D = c[-1], E = c[0], F = c[1], H = c[P];
            uint32_t e0 = E, e1 = E, e2 = E, e3 = E;
            if (B != H && D != F) {
                if (D == B) e0 = D;
                if (B == F) e1 = F;
                if (D == H) e2 = D;
                if (H == F) e3 = F;
            }
            o0[2 * x] = e0;
            o0[2 * x + 1] = e1;
            o1[2 * x] = e2;
            o1[2 * x + 1] = e3;
        }
    }
}

void scale3x(const Image& src, Image& dst) {
    const Padded pad(src);
    const int P = pad.pitch;
    dst.resize(src.width * 3, src.height * 3);
    for (int y = 0; y < src.height; ++y) {
        const uint32_t* c = pad.at(0, y);
        uint32_t* r[3] = {out_row(dst, 3 * y), out_row(dst, 3 * y + 1), out_row(dst, 3 * y + 2)};
        for (int x = 0; x < src.width; ++x, ++c) {
            const uint32_t A = c[-P - 1], B = c[-P], C = c[-P + 1];
            const uint32_t D = c[-1], E = c[0], F = c[1];
            const uint32_t G = c[P - 1], H = c[P], I = c[P + 1];
            uint32_t o[9] = {E, E, E, E, E, E, E, E, E};
            if (B != H && D != F) {
                o[0] = D == B ? D : E;
                o[1] = ((D == B && E != C) || (B == F && E != A)) ? B : E;
                o[2] = B == F ? F : E;
                o[3] = ((D == B && E != G) || (D == H && E != A)) ? D : E;
                o[5] = ((B == F && E != I) || (H == F && E != C)) ? F : E;
                o[6] = D == H ? D : E;
                o[7] = ((D == H && E != I) || (H == F && E != G)) ? H : E;
                o[8] = H == F ? F : E;
            }
            for (int k = 0; k < 9; ++k) r[k / 3][3 * x + k % 3] = o[k];
        }
    }
}

namespace {

// Coarse "darkness": sum of the colour channels plus one, weighted by
// 256 - alpha. MMPX treats darker / more opaque pixels as foreground when
// breaking ties.
inline uint32_t luma(uint32_t c) {
    const uint32_t alpha = c >> 24;
    return ((c & 0xFF) + ((c >> 8) & 0xFF) + ((c >> 16) & 0xFF) + 1u) * (256u - alpha);
}

inline bool same(uint32_t v, uint32_t a, uint32_t b) { return v == a && v == b; }
inline bool same(uint32_t v, uint32_t a, uint32_t b, uint32_t c) { return v == a && v == b && v == c; }
inline bool same(uint32_t v, uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    return v == a && v == b && v == c && v == d;
}
inline bool any_of(uint32_t v, uint32_t a, uint32_t b, uint32_t c) { return v == a || v == b || v == c; }
inline bool differs(uint32_t v, uint32_t a, uint32_t b) { return v != a && v != b; }
inline bool differs(uint32_t v, uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    return v != a && v != b && v != c && v != d;
}

}  // namespace

void mmpx2x(const Image& src, Image& dst) {
    const Padded pad(src);
    const int P2 = pad.pitch;
    dst.resize(src.width * 2, src.height * 2);
    for (int y = 0; y < src.height; ++y) {
        const uint32_t* c = pad.at(0, y);
        uint32_t* o0 = out_row(dst, 2 * y);
        uint32_t* o1 = out_row(dst, 2 * y + 1);
        for (int x = 0; x < src.width; ++x, ++c) {
            // relative source access: s(dx, dy)
            auto s = [c, P2](int dx, int dy) { return c[dy * P2 + dx]; };
            // 3x3 neighbourhood A..I (row by row) around E
            const uint32_t A = c[-P2 - 1], B = c[-P2], C = c[-P2 + 1];
            const uint32_t D = c[-1], E = c[0], F = c[1];
            const uint32_t G = c[P2 - 1], H = c[P2], I = c[P2 + 1];
            // J K / L M: the 2x2 output block, nearest by default
            uint32_t J = E, K = E, L = E, M = E;

            // In a flat 3x3 region no rule can change anything.
            if (!(A == E && B == E && C == E && D == E && F == E && G == E && H == E && I == E)) {
                // tips of the diamond around the neighbourhood
                const uint32_t P = s(0, -2), S = s(0, 2), Q = s(-2, 0), R = s(2, 0);
                const uint32_t Bl = luma(B), Dl = luma(D), El = luma(E), Fl = luma(F), Hl = luma(H);

                // 1:1 (diagonal) edges, as in EPX, but only refining the darker
                // side, keeping sharp corners and single-pixel bumps.
                if (D == B && differs(D, H, F) && (El >= Dl || E == A) && any_of(E, A, C, G) &&
                    (El < Dl || A != D || E != P || E != Q))
                    J = D;
                if (B == F && differs(B, D, H) && (El >= Bl || E == C) && any_of(E, A, C, I) &&
                    (El < Bl || C != B || E != P || E != R))
                    K = B;
                if (H == D && differs(H, F, B) && (El >= Hl || E == G) && any_of(E, A, G, I) &&
                    (El < Hl || G != H || E != S || E != Q))
                    L = H;
                if (F == H && differs(F, B, D) && (El >= Fl || E == I) && any_of(E, C, G, I) &&
                    (El < Fl || I != F || E != R || E != S))
                    M = F;

                // Intersections: connect the inside of a diagonal corner made by
                // two lines, unless the pattern continues (checkerboards).
                if (E != F && same(E, C, I, D, Q) && same(F, B, H) && F != s(3, 0)) K = M = F;
                if (E != D && same(E, A, G, F, R) && same(D, B, H) && D != s(-3, 0)) J = L = D;
                if (E != H && same(E, G, I, B, P) && same(H, D, F) && H != s(0, 3)) L = M = H;
                if (E != B && same(E, A, C, H, S) && same(B, D, F) && B != s(0, -3)) J = K = B;

                // Triangle tips: restore bright tips against a dark background.
                if (Bl < El && same(E, G, H, I, S) && differs(E, A, D, C, F)) J = K = B;
                if (Hl < El && same(E, A, B, C, P) && differs(E, D, G, I, F)) L = M = H;
                if (Fl < El && same(E, A, D, G, Q) && differs(E, B, C, I, H)) K = M = F;
                if (Dl < El && same(E, C, F, I, R) && differs(E, B, A, G, H)) J = L = D;

                // 2:1 edges: extend the reach of the rules above by copying an
                // already assigned output pixel along a shallow edge.
                if (H != B) {
                    if (H != A && H != E && H != C) {
                        if (same(H, G, F, R) && differs(H, D, s(2, -1))) L = M;
                        if (same(H, I, D, Q) && differs(H, F, s(-2, -1))) M = L;
                    }
                    if (B != I && B != G && B != E) {
                        if (same(B, A, F, R) && differs(B, D, s(2, 1))) J = K;
                        if (same(B, C, D, Q) && differs(B, F, s(-2, 1))) K = J;
                    }
                }
                if (F != D) {
                    if (D != I && D != E && D != C) {
                        if (same(D, A, H, S) && differs(D, B, s(1, 2))) J = L;
                        if (same(D, G, B, P) && differs(D, H, s(1, -2))) L = J;
                    }
                    if (F != E && F != A && F != G) {
                        if (same(F, C, H, S) && differs(F, B, s(-1, 2))) K = M;
                        if (same(F, I, B, P) && differs(F, H, s(-1, -2))) M = K;
                    }
                }
            }
            o0[2 * x] = J;
            o0[2 * x + 1] = K;
            o1[2 * x] = L;
            o1[2 * x + 1] = M;
        }
    }
}

bool upscale_filtered(const Image& src, Filter filter, int factor, Image& dst) {
    if (filter == Filter::Hd) return false;
    if (factor <= 1 || filter == Filter::Nearest) {
        dst = upscale(src, factor);
        return true;
    }
    int twos = 0, threes = 0, rest = factor;
    while (rest % 2 == 0) {
        rest /= 2;
        ++twos;
    }
    while (rest % 3 == 0) {
        rest /= 3;
        ++threes;
    }
    Image cur = src, tmp;
    for (int i = 0; i < twos; ++i) {
        if (filter == Filter::Mmpx)
            mmpx2x(cur, tmp);
        else
            scale2x(cur, tmp);
        std::swap(cur, tmp);
    }
    for (int i = 0; i < threes; ++i) {
        scale3x(cur, tmp);
        std::swap(cur, tmp);
    }
    dst = rest > 1 ? upscale(cur, rest) : std::move(cur);
    return true;
}

}  // namespace spritegen
