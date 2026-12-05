// Seed-derived random streams for the new (non-classic) features.
//
// The classic pipeline must keep consuming GodotRandom exactly as the Godot
// original does, so every new feature draws from its own stream instead:
// FeatureRng(seed, salt("eyes")), with stable sub-streams via fork(key).
#pragma once

#include <cstdint>
#include <string_view>

namespace spritegen {

// SplitMix64 finalizer.
constexpr uint64_t mix64(uint64_t z) {
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

// FNV-1a 64 of a feature name.
constexpr uint64_t salt(std::string_view s) {
    uint64_t h = 1469598103934665603ULL;
    for (char c : s) h = (h ^ static_cast<uint8_t>(c)) * 1099511628211ULL;
    return h;
}

class FeatureRng {
public:
    FeatureRng(uint64_t seed, uint64_t salt_value) : state_(mix64(seed ^ mix64(salt_value))) {}

    // An independent, stable sub-stream identified by `key`.
    FeatureRng fork(uint64_t key) const {
        FeatureRng r(*this);
        r.state_ = mix64(state_ ^ mix64(key + 0x9E3779B97F4A7C15ULL));
        return r;
    }

    uint64_t next() {
        state_ += 0x9E3779B97F4A7C15ULL;
        return mix64(state_);
    }
    // [0, 1)
    double uniform() { return static_cast<double>(next() >> 11) * 0x1.0p-53; }
    double range(double lo, double hi) { return lo + (hi - lo) * uniform(); }
    // [0, n) for n > 0
    int below(int n) { return static_cast<int>(((next() >> 32) * static_cast<uint64_t>(n)) >> 32); }
    bool chance(double p) { return uniform() < p; }

private:
    uint64_t state_;
};

}  // namespace spritegen
