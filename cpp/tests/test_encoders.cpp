// GIF / APNG / strip encoders, checked with small strict decoders written
// here (independent of the encoder code).
#include <cstring>
#include <map>
#include <random>
#include <set>

#include "check.hpp"
#include "spritegen/gif.hpp"
#include "spritegen/png.hpp"
#include "spritegen/sheet.hpp"

using namespace spritegen;

namespace {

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
bool lzw_decode(const std::vector<uint8_t>& data, int min_code, std::size_t expect, std::vector<uint8_t>& out,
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

GifFile read_gif(const std::vector<uint8_t>& b) {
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

void lzw_roundtrip(const std::vector<uint8_t>& idx, int min_code, const char* what) {
    std::vector<uint8_t> blocks;
    gif_lzw(idx.data(), idx.size(), min_code, blocks);
    std::vector<uint8_t> data;
    for (std::size_t p = 0; p < blocks.size() && blocks[p] != 0;) {
        const int len = blocks[p++];
        CHECK(len <= 255, "sub-block too long");
        data.insert(data.end(), blocks.begin() + p, blocks.begin() + p + len);
        p += len;
    }
    CHECK(!blocks.empty() && blocks.back() == 0, "%s: missing block terminator", what);
    std::vector<uint8_t> out;
    std::string err;
    const bool ok = lzw_decode(data, min_code, idx.size(), out, err);
    CHECK(ok && out == idx, "%s: LZW round trip failed (%s)", what, err.c_str());
}

// --- APNG chunk walker -----------------------------------------------------

uint32_t crc32(const uint8_t* d, std::size_t n) {
    uint32_t c = 0xFFFFFFFFu;
    for (std::size_t i = 0; i < n; ++i) {
        c ^= d[i];
        for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
    }
    return c ^ 0xFFFFFFFFu;
}

uint32_t be32(const uint8_t* p) {
    return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3];
}

}  // namespace

TEST_SUITE(gif) {
    std::mt19937 rng(5);
    // LZW: edge cases around code-width growth, dictionary resets and EOI
    lzw_roundtrip({0}, 2, "single pixel");
    lzw_roundtrip({1, 1, 1, 1, 1, 1, 1, 1}, 2, "constant run");
    lzw_roundtrip(std::vector<uint8_t>(100000, 3), 2, "long constant run");
    for (int min_code = 2; min_code <= 8; ++min_code) {
        const int colors = 1 << min_code;
        for (int len : {1, 2, 3, 7, 254, 255, 256, 511, 512, 1000, 4093, 4094, 4095, 4096, 4097, 20000, 70000}) {
            std::vector<uint8_t> idx(len);
            for (auto& v : idx) v = static_cast<uint8_t>(rng() % colors);
            lzw_roundtrip(idx, min_code, "random");
            for (auto& v : idx) v = static_cast<uint8_t>((rng() % 7 == 0) ? rng() % colors : 0);
            lzw_roundtrip(idx, min_code, "sparse");
        }
    }
    // exhaustive-ish: every length around the 9->10..12 bit boundaries
    for (int len = 1; len < 1400; len += 3) {
        std::vector<uint8_t> idx(len);
        for (auto& v : idx) v = static_cast<uint8_t>(rng() % 4);
        lzw_roundtrip(idx, 2, "boundary sweep");
    }

    // palette: sorted, index 0 transparent, too many colours rejected
    PaletteMap pal;
    CHECK(pal.set({0xFF0000FFu, 0xFF00FF00u, 0x00123456u, 0xFF0000FFu}), "palette set");
    CHECK(pal.colors().size() == 3 && pal.colors()[0] == 0 && pal.colors()[1] < pal.colors()[2], "palette order");
    CHECK(pal.index(0x00FFFFFFu) == 0 && pal.index(0x7FFFFFFFu) == 0, "transparent pixels map to 0");
    std::vector<uint32_t> many;
    for (uint32_t i = 0; i < 300; ++i) many.push_back(0xFF000000u | i);
    CHECK(!pal.set(many), "more than 255 colours must be rejected");

    // whole file: frames, delays, loop extension, disposal
    std::vector<Image> frames(5);
    for (int f = 0; f < 5; ++f) {
        frames[f].resize(17, 9);
        for (int y = 0; y < 9; ++y)
            for (int x = 0; x < 17; ++x)
                if ((x + y + f) % 3)
                    frames[f].set(x, y, 0xFF000000u | (((x + f) % 6) * 40u) | (((y % 4) * 60u) << 8));
    }
    const std::vector<uint16_t> delays = frame_delays_cs(5, 12.0);
    const GifFile g = read_gif(encode_gif(frames, delays));
    CHECK(g.error.empty(), "gif parse: %s", g.error.c_str());
    CHECK(g.width == 17 && g.height == 9 && g.frames.size() == 5 && g.loops == 0, "gif structure");
    for (std::size_t f = 0; f < g.frames.size(); ++f) {
        CHECK(g.frames[f].delay == delays[f] && g.frames[f].disposal == 2 && g.frames[f].transparent &&
                  g.frames[f].transparent_index == 0,
              "gif frame %zu control", f);
        bool same = true;
        for (int i = 0; i < 17 * 9; ++i) {
            const uint32_t want = frames[f].get(i % 17, i / 17);
            const uint8_t k = g.frames[f].indices[i];
            same &= (want >> 24) < 128 ? k == 0 : (k != 0 && (g.table[k] | 0xFF000000u) == want);
        }
        CHECK(same, "gif frame %zu pixels", f);
    }
    // delays: cumulative rounding, never below 2 cs
    const std::vector<uint16_t> d = frame_delays_cs(12, 12.0);
    int sum = 0;
    for (uint16_t v : d) sum += v;
    CHECK(sum == 100, "12 frames at 12 fps should last exactly 1 s (got %d cs)", sum);
    for (uint16_t v : frame_delays_cs(10, 200.0)) CHECK(v >= 2, "delay below 2 cs");
    const std::vector<int> ms = frame_durations_ms(7, 9.5);
    int msum = 0;
    for (int v : ms) msum += v;
    CHECK(msum == static_cast<int>(std::llround(7000 / 9.5)), "duration total %d", msum);
}

TEST_SUITE(apng) {
    std::vector<Image> frames(4);
    for (int f = 0; f < 4; ++f) {
        frames[f].resize(5, 3);
        frames[f].set(f, 1, 0xFF00FF00u);
    }
    std::vector<ApngFrame> af;
    for (const Image& f : frames) af.push_back(ApngFrame{&f, 1, 12});
    const std::vector<uint8_t> b = encode_apng(af);
    CHECK(b.size() > 8 && std::memcmp(b.data(), "\x89PNG\r\n\x1a\n", 8) == 0, "apng signature");
    std::vector<std::string> order;
    std::vector<uint32_t> seqs;
    uint32_t num_frames = 0, num_plays = 99;
    bool crc_ok = true;
    for (std::size_t p = 8; p + 12 <= b.size();) {
        const uint32_t len = be32(&b[p]);
        const std::string type(reinterpret_cast<const char*>(&b[p + 4]), 4);
        crc_ok &= crc32(&b[p + 4], len + 4) == be32(&b[p + 8 + len]);
        const uint8_t* data = &b[p + 8];
        order.push_back(type);
        if (type == "acTL") {
            num_frames = be32(data);
            num_plays = be32(data + 4);
        } else if (type == "fcTL" || type == "fdAT") {
            seqs.push_back(be32(data));
            if (type == "fcTL")
                CHECK(be32(data + 4) == 5 && be32(data + 8) == 3 && data[20] == 0 && data[21] == 1 && data[22] == 0 &&
                          data[23] == 12 && data[24] == 0 && data[25] == 0,
                      "fcTL fields");
        }
        p += 12 + len;
    }
    CHECK(crc_ok, "apng chunk CRCs");
    CHECK(num_frames == 4 && num_plays == 0, "acTL");
    // indexed files (few colours) also carry PLTE / tRNS before the frames
    std::vector<std::string> core;
    bool palette = false;
    for (const std::string& t : order) {
        if (t == "PLTE" || t == "tRNS") {
            palette = true;
            continue;
        }
        core.push_back(t);
    }
    const std::vector<std::string> want = {"IHDR", "acTL", "fcTL", "IDAT", "fcTL", "fdAT", "fcTL",
                                           "fdAT", "fcTL", "fdAT", "IEND"};
    CHECK(core == want, "apng chunk order");
    CHECK(palette && order[1] == "PLTE", "few colours should be stored indexed");
    bool gapless = true;
    for (std::size_t i = 0; i < seqs.size(); ++i) gapless &= seqs[i] == i;
    CHECK(gapless && seqs.size() == 7, "apng sequence numbers");
}
