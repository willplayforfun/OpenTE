#pragma once

// The simulation's random numbers. The whole state is one integer, so a saved
// game carries on with the same numbers on every platform.

#include <cstdint>
#include <limits>

namespace opente::sim {

/// PCG32. Usable wherever the standard library wants a random bit generator.
class Random {
public:
    using result_type = std::uint32_t;

    static constexpr result_type min() { return 0; }
    static constexpr result_type max() { return std::numeric_limits<result_type>::max(); }

    Random() = default;
    explicit Random(std::uint64_t seed) { this->seed(seed); }

    void seed(std::uint64_t seed) {
        state_ = 0;
        (*this)();
        state_ += seed;
        (*this)();
    }

    result_type operator()() {
        const std::uint64_t old = state_;
        state_ = old * 6364136223846793005ULL + 1442695040888963407ULL;
        const auto mixed = static_cast<std::uint32_t>(((old >> 18) ^ old) >> 27);
        const auto turn = static_cast<std::uint32_t>(old >> 59);
        return (mixed >> turn) | (mixed << ((32 - turn) & 31));
    }

    std::uint64_t state() const { return state_; }
    void set_state(std::uint64_t state) { state_ = state; }

private:
    std::uint64_t state_ = 0x853c49e6748fea9bULL;
};

}  // namespace opente::sim
