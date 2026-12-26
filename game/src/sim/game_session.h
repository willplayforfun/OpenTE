#pragma once

// The state of one game in progress: the world, the clock and calendar, and the
// families. It has no SDL in it; scenes are views over it. Sources for the
// behaviour are in the RE project's game-flow-re.md.

#include <memory>
#include <string>
#include <vector>

#include "data/registry.h"
#include "world/world.h"

namespace opente::sim {

/// What the New Game screens choose.
struct NewGameSettings {
    std::string episode_id;
    int family = 0;  // index into the episode's players
    int colour = 1;  // 1..4: yellow, red, blue, teal (`pla1`..`pla4`)
};

struct Player {
    std::string family;
    std::string region;  // start region id
    int colour = 1;
    int money = 0;
    int number = 0;  // 1-based `play` record; what a building's owner refers to
};

/// The human family's headquarters.
struct Home {
    int region = 0;  // index in the world
    int x = 0;       // tile
    int y = 0;
};

class GameSession {
public:
    static constexpr double kTickMs = 500.0;  // game-clock time
    /// Speed codes are 8.8 fixed point, so this is 1x.
    static constexpr int kNormalSpeed = 0x100;

    /// Builds a fresh game. Null if the episode cannot be loaded.
    static std::unique_ptr<GameSession> start(const data::DataRegistry& registry,
                                              const NewGameSettings& settings);

    const std::string& episode_id() const { return episode_id_; }
    world::World& world() { return world_; }
    const world::World& world() const { return world_; }

    const std::vector<Player>& players() const { return players_; }
    const Player& human() const { return players_[human_]; }
    const Home& home() const { return home_; }
    int money() const { return players_[human_].money; }
    /// The flag colour of a building's owner: 1..4, or 0 (white) if unowned.
    int colour_of(int owner) const;
    /// The animation clock: real time that stops while paused and ignores the
    /// speed setting.
    double animation_ms() const { return animation_ms_; }
    void set_money(int money) { players_[human_].money = money; }
    /// Runs the clock for `real_ms` of real time.
    void advance(double real_ms);
    long long tick() const { return tick_; }
    int year() const { return year_; }  // negative is BC

    /// PAUSE toggles; picking a speed also resumes.
    void set_speed(int code);
    int speed() const { return speed_; }
    bool paused() const { return paused_; }

private:
    GameSession() = default;
    void step();
    /// Finds the headquarters of `play` record `family` (0-based).
    void find_home(int family);
    /// Puts each headquarters on its region's building list. Those that belong
    /// to no family in the game are left out.
    void add_headquarters(const data::DataRegistry& registry);

    std::string episode_id_;
    world::World world_;
    std::vector<Player> players_;
    std::size_t human_ = 0;
    Home home_;

    long long tick_ = 0;
    int year_ = 0;
    int ticks_per_year_ = 1;
    double pending_ms_ = 0.0;
    double animation_ms_ = 0.0;
    int speed_ = kNormalSpeed;
    bool paused_ = false;
};

}  // namespace opente::sim
