#pragma once

// Saved games. A save is a JSON document holding a description of the game (for
// listing saves without loading them), the whole state of the GameSession, and
// whatever the view wants back, which the simulation carries but does not read.
//
// What the map and game data already say is not saved: a region records only
// the tiles and buildings play has changed.
//
// Changing what is saved: see `kSaveFormatVersion`.

#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "data/registry.h"
#include "sim/game_session.h"

namespace opente::sim {

/// The version of the save layout this build writes. Raise it whenever the
/// meaning or shape of anything saved changes, and add the matching entry to
/// `save_upgrades()`.
inline constexpr int kSaveFormatVersion = 12;

/// Turns a document of one version into the next.
struct SaveUpgrade {
    int from = 0;
    /// Null if the change is breaking: saves of version `from` and older cannot
    /// be loaded.
    void (*apply)(nlohmann::json& document) = nullptr;
};

/// The upgrades from every older version, one per version.
const std::vector<SaveUpgrade>& save_upgrades();

/// Why a save could not be read.
class SaveError : public std::runtime_error {
public:
    enum class Kind {
        Corrupted,     // not a save, or damaged
        TooNew,        // written by a later version of the game
        Incompatible,  // too old to be upgraded
    };
    SaveError(Kind kind, const std::string& what) : std::runtime_error(what), kind_(kind) {}
    Kind kind() const { return kind_; }

private:
    Kind kind_;
};

/// Brings a document up to `current`, applying one upgrade after another. Throws
/// `SaveError` if it is from the future or an upgrade is missing or breaking.
void upgrade_save(nlohmann::json& document, const std::vector<SaveUpgrade>& upgrades,
                  int current);

/// What a list of saves shows about one, and what tells copies of it apart.
struct SaveInfo {
    std::string id;    // unique to this save; stays when it is written over
    std::string name;  // the player's, or the default
    int revision = 1;  // how many times it has been written
    std::int64_t saved_at = 0;  // seconds since 1970, UTC
    std::string episode_id;
    std::string family;
    int year = 0;  // negative is BC
};

struct SaveDocument {
    SaveInfo info;
    nlohmann::json state;  // the game, from `write_state`
    nlohmann::json view = nlohmann::json::object();
};

/// Fills in the parts of `info` that come from the game itself.
void describe(SaveInfo& info, const GameSession& session);

/// The whole state of a game.
nlohmann::json write_state(const GameSession& session);

/// The game that `state` describes. The session keeps reading `registry`, which
/// must outlive it. Throws `SaveError`.
std::unique_ptr<GameSession> read_state(const data::DataRegistry& registry,
                                        const nlohmann::json& state);

/// A document as the text of a save file.
std::string encode_save(const SaveDocument& document);

/// Reads the text of a save file, upgrading it if it is old. Throws `SaveError`.
SaveDocument decode_save(const std::string& text);

}  // namespace opente::sim
