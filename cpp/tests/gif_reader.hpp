// A small strict GIF reader for the tests (independent of the encoder code).
#pragma once

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace sgtest {

// --- strict GIF reader -----------------------------------------------------

struct GifFrame {
    int delay = 0;
    int disposal = 0;
    bool transparent = false;
    int transparent_index = 0;
    std::vector<uint8_t> indices;
};

struct GifFile {
    int width = 0, height = 0;
    std::vector<uint32_t> table;
    int loops = -1;
    std::vector<GifFrame> frames;
    std::string error;
};

// LZW decode exactly as the GIF spec describes; any deviation is an error.
inline bool lzw_decode(const std::vector<uint8_t>& data, int min_code, std::size_t expect, std::vector<uint8_t>& out,
                std::string& err) {
    const int clear = 1 << min_code, eoi = clear + 1;
    int width = min_code + 1;
    std::size_t bitpos = 0;
    auto read = [&](int w, int& code) {
        if (bitpos + w > data.size() * 8) return false;
        code = 0;
        for (int i = 0; i < w; ++i, ++bitpos) code |= ((data[bitpos >> 3] >> (bitpos & 7)) & 1) << i;
        return true;
    };
    std::vector<std::vector<uint8_t>> dict;
    auto reset = [&] {
        dict.assign(clear + 2, {});
        for (int i = 0; i < clear; ++i) dict[i] = {static_cast<uint8_t>(i)};
        width = min_code + 1;
    };
    reset();
    int prev = -1;
    bool first = true;
    for (;;) {
        int code;
        if (!read(width, code)) {
            err = "LZW data ended without EOI";
            return false;
        }
        if (first && code != clear) {
            err = "LZW stream does not start with CLEAR";
            return false;
        }
        first = false;
        if (code == clear) {
            reset();
            prev = -1;
            continue;
        }
        if (code == eoi) break;
        std::vector<uint8_t> entry;
        if (code < static_cast<int>(dict.size())) {
            entry = dict[code];
        } else if (code == static_cast<int>(dict.size()) && prev >= 0) {
            entry = dict[prev];
            entry.push_back(dict[prev][0]);
        } else {
            err = "invalid LZW code " + std::to_string(code);
            return false;
        }
        out.insert(out.end(), entry.begin(), entry.end());
        if (prev >= 0 && dict.size() < 4096) {
            std::vector<uint8_t> e = dict[prev];
            e.push_back(entry[0]);
            dict.push_back(e);
        }
        if (static_cast<int>(dict.size()) == (1 << width) && width < 12) ++width;
        prev = code;
    }
    if (out.size() != expect) {
        err = "decoded " + std::to_string(out.size()) + " pixels, expected " + std::to_string(expect);
        return false;
    }
    return true;
}

inline GifFile read_gif(const std::vector<uint8_t>& b) {
    GifFile g;
    std::size_t p = 0;
    auto need = [&](std::size_t n) { return p + n <= b.size(); };
    auto u16 = [&] {
        const int v = b[p] | (b[p + 1] << 8);
        p += 2;
        return v;
    };
    if (!need(13) || std::memcmp(b.data(), "GIF89a", 6) != 0) {
        g.error = "bad header";
        return g;
    }
    p = 6;
    g.width = u16();
    g.height = u16();
    const int packed = b[p++];
    p += 2;
    if (packed & 0x80) {
        const int n = 1 << ((packed & 7) + 1);
        if (!need(3 * n)) {
            g.error = "truncated colour table";
            return g;
        }
        for (int i = 0; i < n; ++i, p += 3) g.table.push_back(b[p] | (b[p + 1] << 8) | (b[p + 2] << 16));
    }
    GifFrame pending;
    while (need(1)) {
        const int tag = b[p++];
        if (tag == 0x3B) return g;
        if (tag == 0x21) {
            const int label = b[p++];
            if (label == 0xF9) {
                const int len = b[p++];
                if (len != 4) {
                    g.error = "bad GCE";
                    return g;
                }
                pending.disposal = (b[p] >> 2) & 7;
                pending.transparent = b[p] & 1;
                ++p;
                pending.delay = u16();
                pending.transparent_index = b[p++];
                if (b[p++] != 0) {
                    g.error = "GCE missing terminator";
                    return g;
                }
            } else {
                // application / other extensions: sub-blocks
                std::vector<uint8_t> blk;
                while (need(1) && b[p] != 0) {
                    const int len = b[p++];
                    blk.insert(blk.end(), b.begin() + p, b.begin() + p + len);
                    p += len;
                }
                ++p;
                if (label == 0xFF && blk.size() >= 14 && std::memcmp(blk.data(), "NETSCAPE2.0", 11) == 0)
                    g.loops = blk[12] | (blk[13] << 8);
            }
        } else if (tag == 0x2C) {
            p += 4;  // position
            const int w = u16(), h = u16();
            const int fpacked = b[p++];
            if (fpacked & 0x80) {
                g.error = "unexpected local table";
                return g;
            }
            const int min_code = b[p++];
            std::vector<uint8_t> data;
            while (need(1) && b[p] != 0) {
                const int len = b[p++];
                if (!need(len)) {
                    g.error = "truncated sub-block";
                    return g;
                }
                data.insert(data.end(), b.begin() + p, b.begin() + p + len);
                p += len;
            }
            ++p;
            GifFrame f = pending;
            if (!lzw_decode(data, min_code, static_cast<std::size_t>(w) * h, f.indices, g.error)) return g;
            g.frames.push_back(f);
            pending = GifFrame{};
        } else {
            g.error = "unknown block " + std::to_string(tag);
            return g;
        }
    }
    g.error = "missing trailer";
    return g;
}

}  // namespace sgtest
