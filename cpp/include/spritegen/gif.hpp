// Animated GIF89a encoder.
#pragma once

#include <cstdint>
#include <vector>

#include "spritegen/image.hpp"

namespace spritegen {

// Maps RGBA colours to GIF palette indices. Index 0 is reserved for
// transparency: pixels with alpha < 128 map to it.
class PaletteMap {
public:
    // Builds the palette from every opaque colour used in `frames` (sorted, so
    // the result does not depend on pixel order). Returns false when more than
    // 255 opaque colours are used.
    bool build(const std::vector<const Image*>& frames);
    // Uses the given opaque colours (alpha >= 128), e.g. SpriteModel::palette().
    bool set(std::vector<uint32_t> colors);

    // Palette index of a pixel; colours missing from the palette map to the
    // nearest entry (RGB distance).
    uint8_t index(uint32_t rgba) const;
    // index -> colour; entry 0 is the transparent placeholder.
    const std::vector<uint32_t>& colors() const { return table_; }
    // log2 of the GIF colour table size (1..8); table size >= colors().size().
    int table_bits() const;

    std::vector<uint8_t> indices(const Image& img) const;

private:
    std::vector<uint32_t> table_;   // [0] transparent, then sorted opaque colours
    std::vector<uint32_t> sorted_;  // opaque colours, sorted (lookup)
};

// LZW-compresses palette indices into GIF image data sub-blocks (without the
// leading minimum-code-size byte), appending to `out`.
void gif_lzw(const uint8_t* indices, std::size_t n, int min_code_size, std::vector<uint8_t>& out);

// Encodes full-canvas frames (all the same size). delays are in 1/100 s;
// loops = 0 repeats forever. Uses disposal "restore to background" so the
// transparent background stays transparent.
std::vector<uint8_t> encode_gif(int width, int height, const PaletteMap& palette,
                                const std::vector<std::vector<uint8_t>>& frames,
                                const std::vector<uint16_t>& delays_cs, int loops = 0);

// Convenience: builds the palette from the frames. Returns an empty vector if
// the frames use more than 255 colours.
std::vector<uint8_t> encode_gif(const std::vector<Image>& frames, const std::vector<uint16_t>& delays_cs,
                                int loops = 0);

}  // namespace spritegen
