#pragma once

// What plays a computer family. It is shown a `PlayerView` and asks for things
// by command, as a screen does. No SDL.

#include <functional>
#include <memory>

#include <nlohmann/json.hpp>

#include "sim/command.h"
#include "sim/player_view.h"

namespace opente::sim {

/// Gives a command for the controller's family and says what came of it.
using Commands = std::function<Result(command::Action)>;

class PlayerController {
public:
    virtual ~PlayerController() = default;
    /// Once a game tick, after the game has moved on.
    virtual void tick(const PlayerView& view, const Commands& commands) {
        static_cast<void>(view);
        static_cast<void>(commands);
    }
    /// While the game is running, with the real time that has passed, which the
    /// game speed has no part in.
    virtual void think(const PlayerView& view, double real_ms, const Commands& commands) {
        static_cast<void>(view);
        static_cast<void>(real_ms);
        static_cast<void>(commands);
    }
    /// Everything it remembers, and puts it back: a loaded game must play on as
    /// the saved one would have.
    virtual nlohmann::json save() const = 0;
    virtual void load(const nlohmann::json& state) = 0;
};

struct Player;
/// Makes the controller for a computer family; null for one that needs none.
using ControllerFactory = std::function<std::unique_ptr<PlayerController>(
    const Player& player, const PlayerView& view, std::uint32_t seed)>;

}  // namespace opente::sim
