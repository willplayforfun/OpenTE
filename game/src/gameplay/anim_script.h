#pragma once

// Runs a building's animation script: a program of three-character
// instructions, an operation and its two-character operand, over variables
// `a`..`z`. `x` is the frame to show. See spec/rendering.md "Building
// animation".

#include <array>
#include <cstddef>
#include <random>
#include <string>

namespace opente::gameplay {

class AnimScript {
public:
    AnimScript() = default;
    /// A script for a sprite of `frames` frames, starting at `now` ms.
    AnimScript(std::string script, int frames, double now);

    /// Runs what is due and returns the frame to show.
    int frame(double now, std::mt19937& random);
    /// Whether the script has run off its end.
    bool finished() const { return finished_; }

private:
    void step(std::mt19937& random);
    int& variable(char name) { return variables_[static_cast<std::size_t>(name - 'a')]; }

    std::string script_;
    std::array<int, 26> variables_{};
    std::size_t next_ = 0;  // instruction
    double due_ = 0.0;      // when it next runs
    int digits_ = 0;        // built up by `_` instructions
    int frames_ = 1;
    int shown_ = 0;
    bool finished_ = false;
};

}  // namespace opente::gameplay
