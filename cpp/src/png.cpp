#include "spritegen/png.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <memory>

#if SPRITEGEN_HAVE_ZLIB
#include <zlib.h>
#endif

namespace spritegen {

namespace {

#if !SPRITEGEN_HAVE_ZLIB
const std::array<uint32_t, 256>& crc_table() {
    static const std::array<uint32_t, 256> table = [] {
        std::array<uint32_t, 256> t{};
        for (uint32_t n = 0; n < 256; ++n) {
            uint32_t c = n;
            for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            t[n] = c;
        }
        return t;
    }();
    return table;
}
#endif

uint32_t crc32_update(uint32_t crc, const uint8_t* data, std::size_t len) {
#if SPRITEGEN_HAVE_ZLIB
    return static_cast<uint32_t>(::crc32(crc, data, static_cast<uInt>(len)));
#else
    const auto& t = crc_table();
    crc ^= 0xFFFFFFFFu;
    for (std::size_t i = 0; i < len; ++i) crc = t[(crc ^ data[i]) & 0xFF] ^ (crc >> 8);
    return crc ^ 0xFFFFFFFFu;
#endif
}

void put32(std::vector<uint8_t>& out, uint32_t v) {
    out.push_back(static_cast<uint8_t>(v >> 24));
    out.push_back(static_cast<uint8_t>(v >> 16));
    out.push_back(static_cast<uint8_t>(v >> 8));
    out.push_back(static_cast<uint8_t>(v));
}

void chunk(std::vector<uint8_t>& out, const char* type, const uint8_t* data, std::size_t len) {
    put32(out, static_cast<uint32_t>(len));
    const std::size_t start = out.size();
    out.insert(out.end(), type, type + 4);
    if (len) out.insert(out.end(), data, data + len);
    put32(out, crc32_update(0, out.data() + start, len + 4));
}

std::vector<uint8_t> deflate_zlib(const std::vector<uint8_t>& raw, int level) {
#if SPRITEGEN_HAVE_ZLIB
    uLongf bound = compressBound(static_cast<uLong>(raw.size()));
    std::vector<uint8_t> out(bound);
    if (level < 0) level = 0;
    if (level > 9) level = 9;
    if (compress2(out.data(), &bound, raw.data(), static_cast<uLong>(raw.size()), level) != Z_OK)
        return {};
    out.resize(bound);
    return out;
#else
    (void)level;
    // zlib header + stored blocks + adler32
    std::vector<uint8_t> out = {0x78, 0x01};
    std::size_t pos = 0;
    do {
        const std::size_t n = std::min<std::size_t>(65535, raw.size() - pos);
        const bool last = pos + n == raw.size();
        out.push_back(last ? 1 : 0);
        out.push_back(static_cast<uint8_t>(n));
        out.push_back(static_cast<uint8_t>(n >> 8));
        out.push_back(static_cast<uint8_t>(~n));
        out.push_back(static_cast<uint8_t>((~n) >> 8));
        out.insert(out.end(), raw.begin() + pos, raw.begin() + pos + n);
        pos += n;
    } while (pos < raw.size());
    uint32_t a = 1, b = 0;
    for (uint8_t v : raw) {
        a = (a + v) % 65521;
        b = (b + a) % 65521;
    }
    put32(out, (b << 16) | a);
    return out;
#endif
}

}  // namespace

bool png_has_zlib() { return SPRITEGEN_HAVE_ZLIB != 0; }

namespace {

// Scanlines with filter type 0 (none).
std::vector<uint8_t> raw_rows(const Image& img) {
    const std::size_t row = static_cast<std::size_t>(img.width) * 4;
    std::vector<uint8_t> raw((row + 1) * img.height);
    for (int y = 0; y < img.height; ++y) {
        raw[y * (row + 1)] = 0;
        std::memcpy(&raw[y * (row + 1) + 1], img.rgba.data() + y * row, row);
    }
    return raw;
}

void ihdr(std::vector<uint8_t>& out, int width, int height) {
    const uint32_t w = static_cast<uint32_t>(width), h = static_cast<uint32_t>(height);
    const uint8_t hdr[13] = {static_cast<uint8_t>(w >> 24), static_cast<uint8_t>(w >> 16),
                             static_cast<uint8_t>(w >> 8),  static_cast<uint8_t>(w),
                             static_cast<uint8_t>(h >> 24), static_cast<uint8_t>(h >> 16),
                             static_cast<uint8_t>(h >> 8),  static_cast<uint8_t>(h),
                             8, 6, 0, 0, 0};  // 8-bit, RGBA, deflate, no filter, no interlace
    chunk(out, "IHDR", hdr, sizeof hdr);
}

void be32(uint8_t* p, uint32_t v) {
    p[0] = static_cast<uint8_t>(v >> 24);
    p[1] = static_cast<uint8_t>(v >> 16);
    p[2] = static_cast<uint8_t>(v >> 8);
    p[3] = static_cast<uint8_t>(v);
}

}  // namespace

std::vector<uint8_t> encode_png(const Image& img, int level) {
    std::vector<uint8_t> out = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    ihdr(out, img.width, img.height);
    const std::vector<uint8_t> z = deflate_zlib(raw_rows(img), level);
    if (z.empty()) return {};
    chunk(out, "IDAT", z.data(), z.size());
    chunk(out, "IEND", nullptr, 0);
    return out;
}

namespace {

// Palette of all colours of the frames (sorted), or empty if more than 256.
std::vector<uint32_t> frame_palette(const std::vector<ApngFrame>& frames) {
    std::vector<uint32_t> cols;
    for (const ApngFrame& f : frames) {
        const std::size_t n = f.img->rgba.size() / 4;
        uint32_t last = 0;
        bool have = false;
        for (std::size_t i = 0; i < n; ++i) {
            uint32_t c;
            std::memcpy(&c, f.img->rgba.data() + i * 4, 4);
            if ((c >> 24) == 0) c = 0;  // all fully transparent pixels are the same
            if (have && c == last) continue;
            cols.push_back(c);
            last = c;
            have = true;
            if (cols.size() > 4096) {
                std::sort(cols.begin(), cols.end());
                cols.erase(std::unique(cols.begin(), cols.end()), cols.end());
                if (cols.size() > 256) return {};
            }
        }
    }
    std::sort(cols.begin(), cols.end());
    cols.erase(std::unique(cols.begin(), cols.end()), cols.end());
    if (cols.size() > 256) return {};
    return cols;
}

std::vector<uint8_t> indexed_rows(const Image& img, const std::vector<uint32_t>& pal) {
    const std::size_t row = static_cast<std::size_t>(img.width);
    std::vector<uint8_t> raw((row + 1) * img.height);
    uint32_t last_c = 1;
    uint8_t last_i = 0;
    for (int y = 0; y < img.height; ++y) {
        raw[y * (row + 1)] = 0;
        for (int x = 0; x < img.width; ++x) {
            uint32_t c;
            std::memcpy(&c, img.pixel(x, y), 4);
            if ((c >> 24) == 0) c = 0;
            if (c != last_c) {
                last_c = c;
                last_i = static_cast<uint8_t>(std::lower_bound(pal.begin(), pal.end(), c) - pal.begin());
            }
            raw[y * (row + 1) + 1 + x] = last_i;
        }
    }
    return raw;
}

}  // namespace

std::vector<uint8_t> encode_apng(const std::vector<ApngFrame>& frames, int loops, int level) {
    if (frames.empty()) return {};
    const int w = frames[0].img->width, h = frames[0].img->height;
    std::vector<uint8_t> out = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    // sprites use few colours: store them indexed (PLTE + tRNS) when possible
    const std::vector<uint32_t> pal = frame_palette(frames);
    const bool indexed = !pal.empty();
    if (indexed) {
        const uint32_t ww = static_cast<uint32_t>(w), hh = static_cast<uint32_t>(h);
        int bits = 8;
        const uint8_t hdr[13] = {static_cast<uint8_t>(ww >> 24), static_cast<uint8_t>(ww >> 16),
                                 static_cast<uint8_t>(ww >> 8),  static_cast<uint8_t>(ww),
                                 static_cast<uint8_t>(hh >> 24), static_cast<uint8_t>(hh >> 16),
                                 static_cast<uint8_t>(hh >> 8),  static_cast<uint8_t>(hh),
                                 static_cast<uint8_t>(bits), 3, 0, 0, 0};  // palette colour type
        chunk(out, "IHDR", hdr, sizeof hdr);
        std::vector<uint8_t> plte, trns;
        for (uint32_t c : pal) {
            plte.push_back(static_cast<uint8_t>(c & 0xFF));
            plte.push_back(static_cast<uint8_t>((c >> 8) & 0xFF));
            plte.push_back(static_cast<uint8_t>((c >> 16) & 0xFF));
            trns.push_back(static_cast<uint8_t>(c >> 24));
        }
        while (!trns.empty() && trns.back() == 255) trns.pop_back();
        chunk(out, "PLTE", plte.data(), plte.size());
        if (!trns.empty()) chunk(out, "tRNS", trns.data(), trns.size());
    } else {
        ihdr(out, w, h);
    }
    uint8_t actl[8];
    be32(actl, static_cast<uint32_t>(frames.size()));
    be32(actl + 4, static_cast<uint32_t>(loops));
    chunk(out, "acTL", actl, sizeof actl);
    uint32_t seq = 0;  // shared by fcTL and fdAT, starting at 0, no gaps
    for (std::size_t f = 0; f < frames.size(); ++f) {
        const ApngFrame& fr = frames[f];
        if (fr.img->width != w || fr.img->height != h) return {};
        uint8_t fctl[26] = {};
        be32(fctl, seq++);
        be32(fctl + 4, static_cast<uint32_t>(w));
        be32(fctl + 8, static_cast<uint32_t>(h));
        // x/y offset 0
        fctl[20] = static_cast<uint8_t>(fr.delay_num >> 8);
        fctl[21] = static_cast<uint8_t>(fr.delay_num);
        fctl[22] = static_cast<uint8_t>(fr.delay_den >> 8);
        fctl[23] = static_cast<uint8_t>(fr.delay_den);
        fctl[24] = 0;  // dispose: none (every frame covers the whole canvas)
        fctl[25] = 0;  // blend: source
        chunk(out, "fcTL", fctl, sizeof fctl);
        const std::vector<uint8_t> z = deflate_zlib(indexed ? indexed_rows(*fr.img, pal) : raw_rows(*fr.img), level);
        if (z.empty()) return {};
        if (f == 0) {
            chunk(out, "IDAT", z.data(), z.size());  // the default image is frame 0
        } else {
            std::vector<uint8_t> fdat(4 + z.size());
            be32(fdat.data(), seq++);
            std::memcpy(fdat.data() + 4, z.data(), z.size());
            chunk(out, "fdAT", fdat.data(), fdat.size());
        }
    }
    chunk(out, "IEND", nullptr, 0);
    return out;
}

bool write_file(const std::string& path, const std::vector<uint8_t>& data) {
    if (data.empty()) return false;
    std::unique_ptr<FILE, int (*)(FILE*)> f(std::fopen(path.c_str(), "wb"), &std::fclose);
    if (!f) return false;
    return std::fwrite(data.data(), 1, data.size(), f.get()) == data.size();
}

bool write_png(const std::string& path, const Image& img, int level) {
    const std::vector<uint8_t> data = encode_png(img, level);
    if (data.empty()) return false;
    std::unique_ptr<FILE, int (*)(FILE*)> f(std::fopen(path.c_str(), "wb"), &std::fclose);
    if (!f) return false;
    return std::fwrite(data.data(), 1, data.size(), f.get()) == data.size();
}

}  // namespace spritegen
