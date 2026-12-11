#include "spritegen/tiles/preview.hpp"

#include <algorithm>
#include <array>
#include <vector>

namespace spritegen::tiles {

// ====================================================== labelled sheets ==

namespace {

// The font: a character on a line of its own, then its seven rows.
const char kFontArt[] = R"font(
!
..#..
..#..
..#..
..#..
..#..
.....
..#..
"
.#.#.
.#.#.
.....
.....
.....
.....
.....
#
.#.#.
.#.#.
#####
.#.#.
#####
.#.#.
.#.#.
%
##..#
##..#
...#.
..#..
.#...
#..##
#..##
&
.##..
#..#.
#.#..
.#...
#.#.#
#..#.
.##.#
'
..#..
..#..
.....
.....
.....
.....
.....
(
...#.
..#..
.#...
.#...
.#...
..#..
...#.
)
.#...
..#..
...#.
...#.
...#.
..#..
.#...
*
.....
..#..
#.#.#
.###.
#.#.#
..#..
.....
+
.....
..#..
..#..
#####
..#..
..#..
.....
,
.....
.....
.....
.....
.##..
..#..
.#...
-
.....
.....
.....
#####
.....
.....
.....
.
.....
.....
.....
.....
.....
.##..
.##..
/
....#
....#
...#.
..#..
.#...
#....
#....
0
.###.
#...#
#..##
#.#.#
##..#
#...#
.###.
1
..#..
.##..
..#..
..#..
..#..
..#..
.###.
2
.###.
#...#
....#
...#.
..#..
.#...
#####
3
.###.
#...#
....#
..##.
....#
#...#
.###.
4
...#.
..##.
.#.#.
#..#.
#####
...#.
...#.
5
#####
#....
####.
....#
....#
#...#
.###.
6
..##.
.#...
#....
####.
#...#
#...#
.###.
7
#####
....#
...#.
..#..
.#...
.#...
.#...
8
.###.
#...#
#...#
.###.
#...#
#...#
.###.
9
.###.
#...#
#...#
.####
....#
...#.
.##..
:
.....
.##..
.##..
.....
.##..
.##..
.....
;
.....
.##..
.##..
.....
.##..
..#..
.#...
<
...#.
..#..
.#...
#....
.#...
..#..
...#.
=
.....
.....
#####
.....
#####
.....
.....
>
.#...
..#..
...#.
....#
...#.
..#..
.#...
?
.###.
#...#
....#
...#.
..#..
.....
..#..
A
.###.
#...#
#...#
#####
#...#
#...#
#...#
B
####.
#...#
#...#
####.
#...#
#...#
####.
C
.###.
#...#
#....
#....
#....
#...#
.###.
D
####.
#...#
#...#
#...#
#...#
#...#
####.
E
#####
#....
#....
####.
#....
#....
#####
F
#####
#....
#....
####.
#....
#....
#....
G
.###.
#...#
#....
#.###
#...#
#...#
.####
H
#...#
#...#
#...#
#####
#...#
#...#
#...#
I
.###.
..#..
..#..
..#..
..#..
..#..
.###.
J
..###
...#.
...#.
...#.
...#.
#..#.
.##..
K
#...#
#..#.
#.#..
##...
#.#..
#..#.
#...#
L
#....
#....
#....
#....
#....
#....
#####
M
#...#
##.##
#.#.#
#.#.#
#...#
#...#
#...#
N
#...#
##..#
#.#.#
#..##
#...#
#...#
#...#
O
.###.
#...#
#...#
#...#
#...#
#...#
.###.
P
####.
#...#
#...#
####.
#....
#....
#....
Q
.###.
#...#
#...#
#...#
#.#.#
#..#.
.##.#
R
####.
#...#
#...#
####.
#.#..
#..#.
#...#
S
.####
#....
#....
.###.
....#
....#
####.
T
#####
..#..
..#..
..#..
..#..
..#..
..#..
U
#...#
#...#
#...#
#...#
#...#
#...#
.###.
V
#...#
#...#
#...#
#...#
#...#
.#.#.
..#..
W
#...#
#...#
#...#
#.#.#
#.#.#
##.##
#...#
X
#...#
#...#
.#.#.
..#..
.#.#.
#...#
#...#
Y
#...#
#...#
.#.#.
..#..
..#..
..#..
..#..
Z
#####
....#
...#.
..#..
.#...
#....
#####
[
.###.
.#...
.#...
.#...
.#...
.#...
.###.
]
.###.
...#.
...#.
...#.
...#.
...#.
.###.
_
.....
.....
.....
.....
.....
.....
#####
a
.....
.....
.###.
....#
.####
#...#
.####
b
#....
#....
#.##.
##..#
#...#
#...#
####.
c
.....
.....
.###.
#....
#....
#...#
.###.
d
....#
....#
.##.#
#..##
#...#
#...#
.####
e
.....
.....
.###.
#...#
#####
#....
.###.
f
..##.
.#..#
.#...
###..
.#...
.#...
.#...
g
.....
.....
.##.#
#..##
.####
....#
.###.
h
#....
#....
#.##.
##..#
#...#
#...#
#...#
i
..#..
.....
.##..
..#..
..#..
..#..
.###.
j
...#.
.....
..##.
...#.
...#.
#..#.
.##..
k
#....
#....
#..#.
#.#..
##...
#.#..
#..#.
l
.##..
..#..
..#..
..#..
..#..
..#..
.###.
m
.....
.....
##.#.
#.#.#
#.#.#
#...#
#...#
n
.....
.....
#.##.
##..#
#...#
#...#
#...#
o
.....
.....
.###.
#...#
#...#
#...#
.###.
p
.....
.....
####.
#...#
####.
#....
#....
q
.....
.....
.##.#
#..##
.####
....#
....#
r
.....
.....
#.##.
##..#
#....
#....
#....
s
.....
.....
.####
#....
.###.
....#
####.
t
.#...
.#...
###..
.#...
.#...
.#..#
..##.
u
.....
.....
#...#
#...#
#...#
#..##
.##.#
v
.....
.....
#...#
#...#
#...#
.#.#.
..#..
w
.....
.....
#...#
#...#
#.#.#
#.#.#
.#.#.
x
.....
.....
#...#
.#.#.
..#..
.#.#.
#...#
y
.....
.....
#...#
#...#
.####
....#
.###.
z
.....
.....
#####
...#.
..#..
.#...
#####
|
..#..
..#..
..#..
..#..
..#..
..#..
..#..
~
.....
.....
.#...
#.#.#
...#.
.....
.....
)font";

// rows of the glyphs, 5 bits each (bit 4 is the left column); unknown characters are a box
const std::array<std::array<uint8_t, 7>, 128>& font() {
    static const std::array<std::array<uint8_t, 7>, 128> table = [] {
        std::array<std::array<uint8_t, 7>, 128> t{};
        for (auto& g : t) g = {0x1F, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1F};
        t[' '] = {};
        int ch = -1, row = 0;
        for (const char* p = kFontArt; *p;) {
            const char* end = p;
            while (*end && *end != '\n') ++end;
            const int len = static_cast<int>(end - p);
            if (len == 1) {
                ch = static_cast<unsigned char>(*p) & 127;
                row = 0;
                t[static_cast<std::size_t>(ch)] = {};
            } else if (len == 5 && ch >= 0 && row < 7) {
                uint8_t bits = 0;
                for (int i = 0; i < 5; ++i) bits = static_cast<uint8_t>((bits << 1) | (p[i] == '#'));
                t[static_cast<std::size_t>(ch)][static_cast<std::size_t>(row++)] = bits;
            }
            p = *end ? end + 1 : end;
        }
        return t;
    }();
    return table;
}

}  // namespace

void fill_rect(Image& img, int x, int y, int w, int h, uint32_t colour) {
    for (int yy = std::max(0, y); yy < std::min(img.height, y + h); ++yy)
        for (int xx = std::max(0, x); xx < std::min(img.width, x + w); ++xx) img.set(xx, yy, colour);
}

int text_width(std::string_view text, int scale) {
    return text.empty() ? 0 : (static_cast<int>(text.size()) * 6 - 1) * scale;
}

void draw_text(Image& img, int x, int y, std::string_view text, uint32_t colour, int scale) {
    for (char raw : text) {
        const auto& g = font()[static_cast<unsigned char>(raw) & 127];
        for (int row = 0; row < 7; ++row)
            for (int col = 0; col < 5; ++col)
                if ((g[static_cast<std::size_t>(row)] >> (4 - col)) & 1) fill_rect(img, x + col * scale, y + row * scale, scale, scale, colour);
        x += 6 * scale;
    }
}

Image make_sheet(std::string_view title, const std::vector<SheetItem>& items, const SheetOptions& o) {
    const int line = 9 * o.text_scale;
    const int columns = std::max(1, o.columns);
    const auto zoom_of = [&](const SheetItem& it) { return it.zoom > 0 ? it.zoom : o.zoom; };
    int cell_w = 0;
    for (const SheetItem& it : items) {
        cell_w = std::max(cell_w, it.image.width * zoom_of(it));
        for (const std::string& s : it.caption) cell_w = std::max(cell_w, text_width(s, o.text_scale));
    }
    const int rows = (static_cast<int>(items.size()) + columns - 1) / columns;
    std::vector<int> row_h(static_cast<std::size_t>(rows), 0);
    for (std::size_t i = 0; i < items.size(); ++i) {
        const int h = items[i].image.height * zoom_of(items[i]) + 4 + static_cast<int>(items[i].caption.size()) * line;
        row_h[i / static_cast<std::size_t>(columns)] = std::max(row_h[i / static_cast<std::size_t>(columns)], h);
    }
    const int title_h = title.empty() ? 0 : 9 * (o.text_scale + 1) + o.gap;
    Image img;
    int height = o.gap + title_h;
    for (int h : row_h) height += h + o.gap;
    img.resize(std::max(o.gap + columns * (cell_w + o.gap), text_width(title, o.text_scale + 1) + 2 * o.gap), height);
    fill_rect(img, 0, 0, img.width, img.height, o.background);
    if (!title.empty()) draw_text(img, o.gap, o.gap, title, o.text, o.text_scale + 1);
    int y = o.gap + title_h;
    for (std::size_t i = 0; i < items.size(); ++i) {
        const int col = static_cast<int>(i % static_cast<std::size_t>(columns));
        const int x = o.gap + col * (cell_w + o.gap);
        const SheetItem& it = items[i];
        const Image big = zoom_of(it) > 1 ? upscale(it.image, zoom_of(it)) : it.image;
        for (int yy = 0; yy < big.height; ++yy)
            for (int xx = 0; xx < big.width; ++xx)
                if (big.get(xx, yy) >> 24) img.set(x + xx, y + yy, big.get(xx, yy));
        int ty = y + big.height + 4;
        for (std::size_t k = 0; k < it.caption.size(); ++k, ty += line)
            draw_text(img, x, ty, it.caption[k], k == 0 ? o.text : o.dim_text, o.text_scale);
        if (col == columns - 1 || i + 1 == items.size()) y += row_h[i / static_cast<std::size_t>(columns)] + o.gap;
    }
    return img;
}

Image repeat(const Image& tile, int nx, int ny) {
    Image img;
    img.resize(tile.width * nx, tile.height * ny);
    for (int j = 0; j < ny; ++j)
        for (int i = 0; i < nx; ++i) blit(img, tile, i * tile.width, j * tile.height);
    return img;
}

// ============================================================== previews ==

Image swatch(const Ctx& c, const Palette& pal, int mat, int n, int fixed_variant, int frame) {
    Image img;
    img.resize(c.T * n, c.T * n);
    Fill v[kVariants];
    for (int k = 0; k < kVariants; ++k) v[k] = kFillFn[mat](c, k, frame);
    for (int ty = 0; ty < n; ++ty)
        for (int tx = 0; tx < n; ++tx) {
            const int k = fixed_variant >= 0 ? fixed_variant
                                             : pick_variant(c.seed * 977 + static_cast<uint64_t>(ty) * 131 + tx);
            for (int y = 0; y < c.T; ++y)
                for (int x = 0; x < c.T; ++x) img.set(tx * c.T + x, ty * c.T + y, pal.ramp[mat][v[k].get(x, y)]);
        }
    return img;
}

Image corner_sheet(TileSet& ts, int lo, int hi, uint32_t backdrop) {
    const int T = ts.c.T;
    Image img;
    img.resize(4 * (T + 1) + 1, 4 * (T + 1) + 1);
    for (int y = 0; y < img.height; ++y)
        for (int x = 0; x < img.width; ++x) img.set(x, y, 0xFF30262Au);
    for (int b = 0; b < 16; ++b) {
        TileKey k;
        for (int i = 0; i < 4; ++i) k.c[i] = static_cast<uint8_t>((b >> i) & 1 ? hi : lo);
        k.variant = 0;
        k.frame = 0;
        const Image& t = ts.tile(k).img;
        for (int y = 0; y < T; ++y)
            for (int x = 0; x < T; ++x) {
                const uint32_t col = t.get(x, y);
                img.set(1 + (b % 4) * (T + 1) + x, 1 + (b / 4) * (T + 1) + y, (col >> 24) ? col : backdrop);
            }
    }
    return img;
}

double orphan_share(const Fill& f) {
    int orphans = 0;
    for (int y = 0; y < f.T; ++y)
        for (int x = 0; x < f.T; ++x) {
            bool alone = true;
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx)
                    if ((dx || dy) && f.get(x + dx, y + dy) == f.get(x, y)) alone = false;
            orphans += alone;
        }
    return static_cast<double>(orphans) / (f.T * f.T);
}

int count_colors(const Image& img) {
    std::vector<uint32_t> v;
    for (int y = 0; y < img.height; ++y)
        for (int x = 0; x < img.width; ++x) v.push_back(img.get(x, y));
    std::sort(v.begin(), v.end());
    return static_cast<int>(std::unique(v.begin(), v.end()) - v.begin());
}

}  // namespace spritegen::tiles
