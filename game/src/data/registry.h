#pragma once

// Loads `game_data/manifest.json` and `game_data/tables/*.json` into typed
// structs (data/types.h). See spec/data-model.md "Loader design
// (C++)".
//
// This loads a single directory. The spec's `load(search_paths)` also merges
// mods over it by id; that comes with mod support.

#include <array>
#include <filesystem>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

#include "data/types.h"

namespace opente::data {

/// The `format_version` of the game data this build reads. Goes up together with
/// `FORMAT_VERSION` in the extractor's `manifest.py`, in the same commit, whenever
/// the extractor's output changes in a way the game reads.
inline constexpr int kGameDataFormatVersion = 19;

struct SpriteEntry {
    std::string id;
    std::string file;
    int width = 0;
    int height = 0;
    int anchor_x = 0;
    int anchor_y = 0;
};

struct TableEntry {
    std::string id;
    std::string file;
};

struct MapEntry {
    std::string id;
    std::string file;
};

struct AudioEntry {
    std::string id;    // e.g. "soun.inte.text", "musi.menu"
    std::string file;
    std::string kind;  // "sound" or "music"
};

struct Manifest {
    std::vector<SpriteEntry> sprites;
    std::vector<TableEntry> tables;
    std::vector<MapEntry> maps;
    std::vector<AudioEntry> audio;
    int format_version = 0;
};

/// Thrown by `DataRegistry::load` if `game_data_dir` doesn't contain a valid
/// `manifest.json`, or by an accessor when given an unknown id.
class DataError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

class DataRegistry {
public:
    /// Loads `manifest.json` and every table listed in it from
    /// `game_data_dir`. Throws `DataError` on missing/unparsable files, or if the
    /// data was made for another version of the game.
    static DataRegistry load(const std::filesystem::path& game_data_dir);

    const std::filesystem::path& game_data_dir() const { return game_data_dir_; }
    const Manifest& manifest() const { return manifest_; }

    const Commodity& commodity(const std::string& id) const;
    const Building& building(const std::string& id) const;
    const Transporter& transporter(const std::string& id) const;
    const std::map<std::string, Transporter>& transporters() const { return transporters_; }
    /// A transporter's figures in an episode; null if either is unknown or it is
    /// not in it.
    const TransporterEpisodeStats* transporter_stats(const std::string& id,
                                                     const std::string& episode) const {
        const auto it = transporters_.find(id);
        return it != transporters_.end() ? it->second.in_episode(episode) : nullptr;
    }
    /// The sprite rows of a transporter, keyed "row0", "row1", ...; null if unknown.
    const std::map<std::string, UnitRow>* unit_rows(const std::string& id) const {
        const auto it = units_.find(id);
        return it != units_.end() ? &it->second : nullptr;
    }
    const Bandit& bandit(const std::string& id) const;
    const std::map<std::string, Bandit>& bandits() const { return bandits_; }
    const Guard& guard(const std::string& id) const;
    const std::map<std::string, Guard>& guards() const { return guards_; }
    const Ability& ability(int index) const;
    const Technology& technology(const std::string& id) const;
    const Episode& episode(const std::string& id) const;
    const EventType& event(const std::string& id) const;

    /// Looks up a UI/localization string by its dotted key (e.g.
    /// "cons.labl.titl"), as exported from `text.{}` into the `strings` table.
    /// Returns `fallback` if the key is absent. Placeholder tokens like
    /// "[1 cost]" are left intact for the caller to substitute. (Returns by
    /// value: `fallback` is a parameter, so a reference to it would dangle.)
    std::string text(const std::string& key, const std::string& fallback = "") const;

    const EconomyConfig& economy() const { return economy_; }
    /// A building animation script, "" if there is none of that name.
    const std::string& animation(const std::string& name) const {
        static const std::string kNone;
        const auto it = animations_.find(name);
        return it != animations_.end() ? it->second : kNone;
    }
    const std::map<std::string, Commodity>& commodities() const { return commodities_; }
    const std::map<std::string, Building>& buildings() const { return buildings_; }
    const std::map<std::string, Episode>& episodes() const { return episodes_; }
    const std::map<std::string, std::string>& strings() const { return strings_; }
    /// The High Scores table the game comes with, by episode, highest first.
    const std::map<std::string, std::vector<ShippedScore>>& shipped_scores() const {
        return shipped_scores_;
    }
    /// A `game.colo` RGB triple (e.g. "unse"), black if unknown.
    std::array<int, 3> map_color(const std::string& id) const {
        const auto it = map_colors_.find(id);
        return it != map_colors_.end() ? it->second : std::array<int, 3>{};
    }

private:
    std::filesystem::path game_data_dir_;
    Manifest manifest_;

    std::map<std::string, Commodity> commodities_;
    std::map<std::string, Building> buildings_;
    std::map<std::string, Transporter> transporters_;
    std::map<std::string, std::map<std::string, UnitRow>> units_;
    std::map<std::string, Bandit> bandits_;
    std::map<std::string, Guard> guards_;
    std::vector<Ability> abilities_;
    std::map<std::string, Technology> technologies_;
    std::map<std::string, Episode> episodes_;
    std::map<std::string, EventType> events_;
    std::map<std::string, std::string> strings_;
    std::map<std::string, std::vector<ShippedScore>> shipped_scores_;
    std::map<std::string, std::array<int, 3>> map_colors_;
    EconomyConfig economy_;
    std::map<std::string, std::string> animations_;
};

}  // namespace opente::data
