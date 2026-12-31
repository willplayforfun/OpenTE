#pragma once

// The computer families. No SDL.

#include <cstdint>
#include <memory>

#include "ai/config.h"
#include "ai/strategy.h"
#include "sim/controller.h"
#include "sim/family.h"

namespace opente::ai {

/// What makes the controllers of a game, going by `config`. Modern families
/// decide as `strategy` says.
sim::ControllerFactory controller_factory(std::shared_ptr<const Config> config,
                                          Strategy strategy = decide);

/// An `AIController_Modern`, which plays a Modern family.
std::unique_ptr<sim::PlayerController> make_modern_controller(const Skill& skill,
                                                              Strategy strategy,
                                                              std::uint32_t seed);

}  // namespace opente::ai
