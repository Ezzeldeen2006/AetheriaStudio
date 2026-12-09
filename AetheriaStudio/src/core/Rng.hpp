#pragma once

#include <cstdint>

namespace primordia {

// Deterministic PCG32 pseudo-random number generator.
// All simulation and procedural generation must use this instead of std::rand().
class Rng {
public:
    explicit constexpr Rng(uint64_t seed = 0x853c49e6748fea9bULL, uint64_t stream = 0xda3e39cb94b95bdbULL) noexcept
        : state_(0), inc_((stream << 1u) | 1u) {
        NextU32();
        state_ += seed;
        NextU32();
    }

    constexpr uint32_t NextU32() noexcept {
        uint64_t oldstate = state_;
        state_ = oldstate * 6364136223846793005ULL + inc_;
        uint32_t xorshifted = static_cast<uint32_t>(((oldstate >> 18u) ^ oldstate) >> 27u);
        uint32_t rot = static_cast<uint32_t>(oldstate >> 59u);
        return (xorshifted >> rot) | (xorshifted << ((0u - rot) & 31u));
    }

    // Uniform float in [0.0f, 1.0f)
    constexpr float NextFloat01() noexcept {
        return static_cast<float>(NextU32() >> 8u) * (1.0f / 16777216.0f);
    }

    constexpr float NextRange(float minVal, float maxVal) noexcept {
        return minVal + (maxVal - minVal) * NextFloat01();
    }

    constexpr uint64_t State() const noexcept { return state_; }

private:
    uint64_t state_;
    uint64_t inc_;
};

} // namespace primordia
