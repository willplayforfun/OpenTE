#pragma once

// The High Scores table behind the score screen. No SDL.
//
// `HighScoreService` is all the screen and the application know of it, so that
// an online leaderboard (a store's or a game service's) can stand in for the
// table on this computer: write another implementation and have the
// application make that one.

#include <cstddef>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "data/registry.h"

namespace opente::core {

struct HighScore {
    int score = 0;
    std::string name;
    int family = 0;  // the family's 1-based `play` record in the episode
};

class HighScoreService {
public:
    /// How many places an episode's table shows.
    static constexpr std::size_t kPlaces = 5;

    virtual ~HighScoreService() = default;

    /// The episodes that have scores.
    virtual std::vector<std::string> episodes() const = 0;
    /// An episode's best scores, highest first, at most `kPlaces`. A service
    /// that has to fetch them returns what it has so far.
    virtual std::vector<HighScore> top(const std::string& episode) const = 0;
    /// Which of those places a new score would take, from 0; nothing if it is
    /// not good enough. A score ranks behind those equal to it.
    std::optional<std::size_t> place(const std::string& episode, int score) const;
    /// What the service calls the player; nothing if the player is to be asked
    /// for a name.
    virtual std::optional<std::string> player_name() const { return std::nullopt; }
    /// Enters a score. A service may send it on later.
    virtual void submit(const std::string& episode, const HighScore& entry) = 0;
    /// Called every frame the screen is up, for a service that works in the
    /// background to take in what has arrived.
    virtual void poll() {}
};

/// The table kept in a file on this computer. Until there is one, it holds the
/// scores the game data comes with.
class LocalHighScores final : public HighScoreService {
public:
    LocalHighScores(std::filesystem::path file,
                    const std::map<std::string, std::vector<data::ShippedScore>>& shipped);

    std::vector<std::string> episodes() const override;
    std::vector<HighScore> top(const std::string& episode) const override;
    void submit(const std::string& episode, const HighScore& entry) override;

private:
    void write() const;

    std::filesystem::path file_;
    std::map<std::string, std::vector<HighScore>> table_;  // highest first
};

}  // namespace opente::core
