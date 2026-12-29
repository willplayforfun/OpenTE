#pragma once

// The simulation's random numbers. The whole state is one integer, and every way
// of drawing on it is here: the standard library's distributions give different
// numbers with different compilers. So a saved game carries on with the same
// numbers on every platform.

#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace opente::sim {

/// PCG32.
class Random {
public:
    Random() = default;
    explicit Random(std::uint64_t seed) { this->seed(seed); }

    void seed(std::uint64_t seed) {
        state_ = 0;
        next();
        state_ += seed;
        next();
    }

    /// A whole number from 0 up to, but not including, `bound`.
    int below(int bound) {
        return static_cast<int>(next() % static_cast<std::uint32_t>(bound));
    }
    /// True `chance` times in a hundred.
    bool percent(int chance) { return below(100) < chance; }
    /// A fraction from 0 up to, but not including, 1.
    float fraction() { return static_cast<float>(below(10000)) / 10000.0f; }

    /// One entry of a list, which must not be empty.
    template <class T>
    const T& pick(const std::vector<T>& list) {
        return list[static_cast<std::size_t>(below(static_cast<int>(list.size())))];
    }
    /// Takes one entry out of a list, which must not be empty.
    template <class T>
    T draw(std::vector<T>& list) {
        const auto at = list.begin() + below(static_cast<int>(list.size()));
        T drawn = std::move(*at);
        list.erase(at);
        return drawn;
    }

    std::uint64_t state() const { return state_; }
    void set_state(std::uint64_t state) { state_ = state; }

private:
    std::uint32_t next() {
        const std::uint64_t old = state_;
        state_ = old * 6364136223846793005ULL + 1442695040888963407ULL;
        const auto mixed = static_cast<std::uint32_t>(((old >> 18) ^ old) >> 27);
        const auto turn = static_cast<std::uint32_t>(old >> 59);
        return (mixed >> turn) | (mixed << ((32 - turn) & 31));
    }

    std::uint64_t state_ = 0x853c49e6748fea9bULL;
};

}  // namespace opente::sim
