// Bit-compatible re-implementation of Godot 3.x's global random number
// generator (RandomPCG, i.e. pcg32 with Godot's default stream), so that a seed
// produces the same sprite as the original GDScript generator.
#pragma once

#include <cstdint>

namespace spritegen {

class GodotRandom {
public:
    static constexpr uint64_t kDefaultInc = 1442695040888963407ULL;  // PCG_DEFAULT_INC_64
    static constexpr double kRandomMax = 4294967295.0;               // RANDOM_MAX

    explicit GodotRandom(uint64_t seed = 0) { set_seed(seed); }

    // GDScript: seed(s)  ->  pcg32_srandom_r(state, s, PCG_DEFAULT_INC_64)
    void set_seed(uint64_t seed) {
        state_ = 0;
        inc_ = (kDefaultInc << 1u) | 1u;
        next();
        state_ += seed;
        next();
    }

    // GDScript: randi()
    uint32_t randi() { return next(); }

    // GDScript: randf()-like double in [0, 1]
    double randd() { return static_cast<double>(next()) / kRandomMax; }

    // GDScript: rand_range(from, to)
    double rand_range(double from, double to) { return randd() * (to - from) + from; }

private:
    uint32_t next() {
        const uint64_t old = state_;
        state_ = old * 6364136223846793005ULL + inc_;
        const uint32_t xorshifted = static_cast<uint32_t>(((old >> 18u) ^ old) >> 27u);
        const uint32_t rot = static_cast<uint32_t>(old >> 59u);
        return (xorshifted >> rot) | (xorshifted << ((0u - rot) & 31u));
    }

    uint64_t state_ = 0;
    uint64_t inc_ = 0;
};

}  // namespace spritegen
