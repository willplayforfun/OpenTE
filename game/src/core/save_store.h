#pragma once

// Where saved games are kept. `SaveStore` holds named blobs of text and knows
// nothing of what is in them, so that a cloud service can stand in for the
// folder on disk. `SaveLibrary` is the player's collection of saves on top of
// one: listing, naming, writing over and deleting.

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "sim/save_game.h"

namespace opente::core {

class SaveStore {
public:
    struct Item {
        std::string key;
        std::int64_t written_at = 0;  // seconds since 1970, UTC
    };

    virtual ~SaveStore() = default;
    virtual std::vector<Item> list() const = 0;
    /// Empty if there is no such item or it cannot be read.
    virtual std::optional<std::string> read(const std::string& key) const = 0;
    /// Replaces the item as a whole: a failure leaves what was there. Throws
    /// `std::runtime_error`.
    virtual void write(const std::string& key, const std::string& text) = 0;
    virtual bool remove(const std::string& key) = 0;
};

/// One `.tesave` file per save in a folder, which is made when first written to.
/// Keys are UTF-8 file names without the extension.
class FolderSaveStore : public SaveStore {
public:
    explicit FolderSaveStore(std::filesystem::path folder) : folder_(std::move(folder)) {}

    std::vector<Item> list() const override;
    std::optional<std::string> read(const std::string& key) const override;
    void write(const std::string& key, const std::string& text) override;
    bool remove(const std::string& key) override;

private:
    std::filesystem::path path_of(const std::string& key) const;

    std::filesystem::path folder_;
};

/// The longest name a save can be given, in characters.
inline constexpr int kMaxSaveNameLength = 24;

/// Whether a character may be part of a save's name.
bool allowed_in_save_name(char32_t c);

/// A name without the spaces at its ends.
std::string trimmed_save_name(const std::string& name);

class SaveLibrary {
public:
    struct Entry {
        std::string key;
        sim::SaveInfo info;  // only the name and time if there is a problem
        /// Set if the save cannot be loaded.
        std::optional<sim::SaveError::Kind> problem;
    };

    explicit SaveLibrary(SaveStore& store) : store_(&store) {}

    /// Every save, the most recently written first.
    std::vector<Entry> list() const;

    /// The save of a name, ignoring the case of ASCII letters.
    std::optional<Entry> find(const std::string& name) const;

    /// Throws `sim::SaveError`.
    sim::SaveDocument load(const std::string& key) const;

    /// Saves the game under a name, writing over the save that already has it.
    /// Throws `std::runtime_error` if it cannot be written.
    void save(const std::string& name, const sim::GameSession& session,
              const nlohmann::json& view);

    bool remove(const std::string& key) { return store_->remove(key); }

    /// The first of `prefix1`, `prefix2`... that no save is called. `pattern` has
    /// `{}` where the number goes.
    std::string unused_name(const std::string& pattern) const;

private:
    SaveStore* store_;
};

}  // namespace opente::core
