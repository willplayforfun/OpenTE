#pragma once

// What the player has chosen on the options screens, kept between runs. No SDL.

#include <array>
#include <filesystem>

#include <nlohmann/json.hpp>

#include "sim/preferences.h"

namespace opente::core {

/// How another family of a new game starts.
enum class Opponent { None, Classic, Modern };

/// Choices that belong to whoever is playing, and apply to every game. They can
/// be changed at any time.
struct UserSettings {
    static constexpr int kMaxVolume = 100, kVolumeStep = 5;
    static constexpr int kMinScrollSpeed = 100, kMaxScrollSpeed = 1500, kScrollStep = 100;
    /// The UI scales offered, smallest first.
    static constexpr std::array<float, 5> kUiScales = {1.0f, 1.5f, 2.0f, 3.0f, 4.0f};

    int sound_volume = 75;
    int music_volume = 75;
    /// Pixels a second across the screen; up and down the map moves half as fast.
    int scroll_speed = 800;

    bool fullscreen = false;
    bool lock_cursor = false;  // keep the pointer inside the window
    float ui_scale = 1.0f;  // one of `kUiScales`

    bool tips = true;  // game play tips and merchant reminders
    bool roster_after_hiring = true;
    bool close_route_after_saving = true;
    bool prevent_overload = true;
    bool warn_unsaved_route = true;
    bool list_all_transporters = true;

    /// What the other families of a new game start as, an `Opponent`, and the
    /// difficulty of a Modern one, a `sim::Difficulty`.
    int default_opponent = static_cast<int>(Opponent::Classic);
    int default_difficulty = 1;
};

struct Settings {
    UserSettings user;
    /// What a new game starts with.
    sim::GamePreferences new_game;
    /// The key table as `input::KeyBindings` writes it; null for the defaults.
    nlohmann::json keys;
};

/// The settings in `file`. Whatever is missing or unreadable is the default.
Settings read_settings(const std::filesystem::path& file);
/// False if the file could not be written.
bool write_settings(const Settings& settings, const std::filesystem::path& file);

}  // namespace opente::core
