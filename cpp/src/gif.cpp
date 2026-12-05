#include "spritegen/gif.hpp"

#include <algorithm>
#include <cstring>

namespace spritegen {

namespace {

inline bool opaque(uint32_t rgba) { return (rgba >> 24) >= 128; }

void put16(std::vector<uint8_t>& out, unsigned v) {
    out.push_back(static_cast<uint8_t>(v & 0xFF));
    out.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
}

// Writes variable-width codes LSB first into 255-byte sub-blocks.
class BitWriter {
public:
    explicit BitWriter(std::vector<uint8_t>& out) : out_(out) {}
    void put(unsigned code, int width) {
        acc_ |= static_cast<uint32_t>(code) << nbits_;
        nbits_ += width;
        while (nbits_ >= 8) {
            byte(static_cast<uint8_t>(acc_ & 0xFF));
            acc_ >>= 8;
            nbits_ -= 8;
        }
    }
    void finish() {
        if (nbits_ > 0) byte(static_cast<uint8_t>(acc_ & 0xFF));
        flush_block();
        out_.push_back(0);  // block terminator
    }

private:
    void byte(uint8_t b) {
        block_[len_++] = b;
        if (len_ == 255) flush_block();
    }
    void flush_block() {
        if (!len_) return;
        out_.push_back(static_cast<uint8_t>(len_));
        out_.insert(out_.end(), block_, block_ + len_);
        len_ = 0;
    }
    std::vector<uint8_t>& out_;
    uint32_t acc_ = 0;
    int nbits_ = 0;
    uint8_t block_[255];
    int len_ = 0;
};

}  // namespace

bool PaletteMap::build(const std::vector<const Image*>& frames) {
    std::vector<uint32_t> cols;
    for (const Image* img : frames) {
        const std::size_t n = img->rgba.size() / 4;
        uint32_t last = 0;
        bool have_last = false;
        for (std::size_t i = 0; i < n; ++i) {
            uint32_t c;
            std::memcpy(&c, img->rgba.data() + i * 4, 4);
            if (!opaque(c) || (have_last && c == last)) continue;
            cols.push_back(c);
            last = c;
            have_last = true;
        }
        std::sort(cols.begin(), cols.end());
        cols.erase(std::unique(cols.begin(), cols.end()), cols.end());
    }
    return set(std::move(cols));
}

bool PaletteMap::set(std::vector<uint32_t> colors) {
    std::vector<uint32_t> cols;
    for (uint32_t c : colors)
        if (opaque(c)) cols.push_back(c | 0xFF000000u);  // GIF has no partial alpha
    std::sort(cols.begin(), cols.end());
    cols.erase(std::unique(cols.begin(), cols.end()), cols.end());
    if (cols.size() > 255) return false;
    sorted_ = cols;
    table_.assign(1, 0u);
    table_.insert(table_.end(), cols.begin(), cols.end());
    return true;
}

int PaletteMap::table_bits() const {
    int bits = 1;
    while ((1u << bits) < table_.size()) ++bits;
    return bits;
}

uint8_t PaletteMap::index(uint32_t rgba) const {
    if (!opaque(rgba)) return 0;
    const uint32_t c = rgba | 0xFF000000u;
    const auto it = std::lower_bound(sorted_.begin(), sorted_.end(), c);
    if (it != sorted_.end() && *it == c) return static_cast<uint8_t>(1 + (it - sorted_.begin()));
    // not in the palette: nearest colour (deterministic: first minimum)
    int best = 0;
    long best_d = -1;
    for (std::size_t i = 0; i < sorted_.size(); ++i) {
        const long dr = static_cast<long>(c & 0xFF) - static_cast<long>(sorted_[i] & 0xFF);
        const long dg = static_cast<long>((c >> 8) & 0xFF) - static_cast<long>((sorted_[i] >> 8) & 0xFF);
        const long db = static_cast<long>((c >> 16) & 0xFF) - static_cast<long>((sorted_[i] >> 16) & 0xFF);
        const long d = dr * dr + dg * dg + db * db;
        if (best_d < 0 || d < best_d) {
            best_d = d;
            best = static_cast<int>(i);
        }
    }
    return sorted_.empty() ? 0 : static_cast<uint8_t>(1 + best);
}

std::vector<uint8_t> PaletteMap::indices(const Image& img) const {
    const std::size_t n = img.rgba.size() / 4;
    std::vector<uint8_t> out(n);
    uint32_t last_c = 0;
    uint8_t last_i = index(0);
    for (std::size_t i = 0; i < n; ++i) {
        uint32_t c;
        std::memcpy(&c, img.rgba.data() + i * 4, 4);
        if (c != last_c) {
            last_c = c;
            last_i = index(c);
        }
        out[i] = last_i;
    }
    return out;
}

void gif_lzw(const uint8_t* idx, std::size_t n, int min_code_size, std::vector<uint8_t>& out) {
    const unsigned clear = 1u << min_code_size;
    const unsigned eoi = clear + 1;
    BitWriter bw(out);
    int width = min_code_size + 1;
    unsigned next = clear + 2;  // next code to assign
    bw.put(clear, width);
    if (n == 0) {
        bw.put(eoi, width);
        bw.finish();
        return;
    }

    // Dictionary: open addressing on (prefix << 8 | symbol), invalidated in
    // O(1) on reset by bumping the generation.
    constexpr unsigned kSlots = 1u << 13;
    struct Slot {
        uint32_t key;
        uint16_t code;
        uint16_t gen;
    };
    std::vector<Slot> dict(kSlots, Slot{0, 0, 0});
    uint16_t gen = 1;
    auto find = [&](uint32_t key) -> int {
        unsigned h = (key * 2654435761u) >> 19;
        for (;;) {
            const Slot& s = dict[h];
            if (s.gen != gen) return -1;
            if (s.key == key) return s.code;
            h = (h + 1) & (kSlots - 1);
        }
    };
    auto insert = [&](uint32_t key, unsigned code) {
        unsigned h = (key * 2654435761u) >> 19;
        while (dict[h].gen == gen) h = (h + 1) & (kSlots - 1);
        dict[h] = Slot{key, static_cast<uint16_t>(code), gen};
    };

    unsigned prefix = idx[0];
    for (std::size_t i = 1; i < n; ++i) {
        const unsigned c = idx[i];
        const uint32_t key = (prefix << 8) | c;
        const int found = find(key);
        if (found >= 0) {
            prefix = static_cast<unsigned>(found);
            continue;
        }
        bw.put(prefix, width);
        const unsigned code = next++;
        insert(key, code);
        // The decoder learns each entry one code later; growing the width
        // once a newly assigned code needs it keeps both sides in step.
        if (code >= (1u << width) && width < 12) ++width;
        if (code == 4095) {
            bw.put(clear, width);
            ++gen;
            if (gen == 0) {  // wrapped: really clear
                std::fill(dict.begin(), dict.end(), Slot{0, 0, 0});
                gen = 1;
            }
            width = min_code_size + 1;
            next = clear + 2;
        }
        prefix = c;
    }
    bw.put(prefix, width);
    // The decoder adds one more entry after reading the last code; if that
    // fills the current width it reads EOI with one more bit.
    if (next == (1u << width) && width < 12) ++width;
    bw.put(eoi, width);
    bw.finish();
}

std::vector<uint8_t> encode_gif(int width, int height, const PaletteMap& palette,
                                const std::vector<std::vector<uint8_t>>& frames,
                                const std::vector<uint16_t>& delays_cs, int loops) {
    std::vector<uint8_t> out = {'G', 'I', 'F', '8', '9', 'a'};
    const int bits = palette.table_bits();
    put16(out, static_cast<unsigned>(width));
    put16(out, static_cast<unsigned>(height));
    out.push_back(static_cast<uint8_t>(0x80 | ((bits - 1) << 4) | (bits - 1)));  // global table
    out.push_back(0);                                                            // background index
    out.push_back(0);                                                            // aspect
    const std::vector<uint32_t>& table = palette.colors();
    for (int i = 0; i < (1 << bits); ++i) {
        const uint32_t c = i < static_cast<int>(table.size()) ? table[i] : 0;
        out.push_back(static_cast<uint8_t>(c & 0xFF));
        out.push_back(static_cast<uint8_t>((c >> 8) & 0xFF));
        out.push_back(static_cast<uint8_t>((c >> 16) & 0xFF));
    }
    if (frames.size() > 1) {  // NETSCAPE2.0 looping
        const uint8_t app[] = {0x21, 0xFF, 0x0B, 'N', 'E', 'T', 'S', 'C', 'A', 'P', 'E', '2', '.', '0', 0x03, 0x01};
        out.insert(out.end(), app, app + sizeof app);
        put16(out, static_cast<unsigned>(loops));
        out.push_back(0);
    }
    const int min_code = std::max(2, bits);
    for (std::size_t f = 0; f < frames.size(); ++f) {
        // graphic control extension: disposal 2 (restore to background), transparent index 0
        out.insert(out.end(), {0x21, 0xF9, 0x04, static_cast<uint8_t>((2 << 2) | 1)});
        put16(out, f < delays_cs.size() ? delays_cs[f] : 10);
        out.push_back(0);  // transparent colour index
        out.push_back(0);
        // image descriptor
        out.push_back(0x2C);
        put16(out, 0);
        put16(out, 0);
        put16(out, static_cast<unsigned>(width));
        put16(out, static_cast<unsigned>(height));
        out.push_back(0);
        out.push_back(static_cast<uint8_t>(min_code));
        gif_lzw(frames[f].data(), frames[f].size(), min_code, out);
    }
    out.push_back(0x3B);
    return out;
}

std::vector<uint8_t> encode_gif(const std::vector<Image>& frames, const std::vector<uint16_t>& delays_cs, int loops) {
    if (frames.empty()) return {};
    std::vector<const Image*> ptrs;
    for (const Image& f : frames) ptrs.push_back(&f);
    PaletteMap pal;
    if (!pal.build(ptrs)) return {};
    std::vector<std::vector<uint8_t>> idx;
    idx.reserve(frames.size());
    for (const Image& f : frames) idx.push_back(pal.indices(f));
    return encode_gif(frames[0].width, frames[0].height, pal, idx, delays_cs, loops);
}

}  // namespace spritegen
