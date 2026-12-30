#pragma once

// What the player has chosen on the options screens, kept between runs. No SDL.

#include <filesystem>

#include <nlohmann/json.hpp>

#include "sim/preferences.h"

namespace opente::core {

/// Choices that belong to whoever is playing, and apply to every game. They can
/// be changed at any time.
struct UserSettings {
    static constexpr int kMaxVolume = 100, kVolumeStep = 5;
    static constexpr int kMinScrollSpeed = 100, kMaxScrollSpeed = 1500, kScrollStep = 100;

    int sound_volume = 75;
    int music_volume = 75;
    /// Pixels a second across the screen; up and down the map moves half as fast.
    int scroll_speed = 800;

    bool fullscreen = false;
    int ui_scale = 1;  // 1 up to `ui::kMaxUiScale`

    bool tips = true;  // game play tips and merchant reminders
    bool roster_after_hiring = true;
    bool close_route_after_saving = true;
    bool prevent_overload = true;
    bool warn_unsaved_route = true;
    bool list_all_transporters = true;
};

struct Settings {
    UserSettings user;
    /// What a new game starts with. `tips` here is not used: see `UserSettings`.
    sim::GamePreferences new_game;
    /// The key table as `input::KeyBindings` writes it; null for the defaults.
    nlohmann::json keys;
};

/// The settings in `file`. Whatever is missing or unreadable is the default.
Settings read_settings(const std::filesystem::path& file);
/// False if the file could not be written.
bool write_settings(const Settings& settings, const std::filesystem::path& file);

}  // namespace opente::core
