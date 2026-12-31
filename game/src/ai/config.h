#pragma once

// The numbers the computer families go by, read from data/ai.json when the
// program starts. No SDL.

#include <array>
#include <filesystem>
#include <memory>

#include "sim/family.h"

namespace opente::ai {

/// What a difficulty changes. It is a matter of pace, never of the rules.
struct Skill {
    double reaction_ms = 0;  // from something happening to acting on it
    double actions_per_minute = 0;  // one command is one action
};

struct Config {
    std::array<Skill, 3> difficulty;  // by `sim::Difficulty`

    const Skill& skill(sim::Difficulty level) const {
        return difficulty[static_cast<std::size_t>(level)];
    }
};

/// Reads a configuration. Throws `std::runtime_error` saying what is wrong if
/// the file is missing, unreadable or lacks a value.
std::shared_ptr<const Config> load_config(const std::filesystem::path& file);

}  // namespace opente::ai
