#include "core/settings.h"

#include <algorithm>
#include <fstream>

#include "core/replace_file.h"

namespace opente::core {

namespace {

/// Gives `field` each setting's section, name and value, and for a number its
/// range.
template <class SettingsT, class Field>
void for_each_setting(SettingsT& settings, Field field) {
    auto& user = settings.user;
    field("user", "sound_volume", user.sound_volume, 0, UserSettings::kMaxVolume);
    field("user", "music_volume", user.music_volume, 0, UserSettings::kMaxVolume);
    field("user", "scroll_speed", user.scroll_speed, UserSettings::kMinScrollSpeed,
          UserSettings::kMaxScrollSpeed);
    field("user", "fullscreen", user.fullscreen);
    field("user", "lock_cursor", user.lock_cursor);
    field("user", "ui_scale", user.ui_scale, UserSettings::kUiScales.front(),
          UserSettings::kUiScales.back());
    field("user", "tips", user.tips);
    field("user", "roster_after_hiring", user.roster_after_hiring);
    field("user", "close_route_after_saving", user.close_route_after_saving);
    field("user", "prevent_overload", user.prevent_overload);
    field("user", "warn_unsaved_route", user.warn_unsaved_route);
    field("user", "list_all_transporters", user.list_all_transporters);
    field("user", "default_opponent", user.default_opponent, 0, 2);
    field("user", "default_difficulty", user.default_difficulty, 0, 2);

    auto& game = settings.new_game;
    field("new_game", "combat", game.combat);
    field("new_game", "random_events", game.random_events);
    field("new_game", "historical_events", game.historical_events);
}

/// Takes `j` into `value` if it is of the right kind.
void read(const nlohmann::json& j, bool& value) {
    if (j.is_boolean()) value = j.get<bool>();
}

void read(const nlohmann::json& j, int& value, int min, int max) {
    if (j.is_number_integer()) value = std::clamp(j.get<int>(), min, max);
}

void read(const nlohmann::json& j, float& value, float min, float max) {
    if (j.is_number()) value = std::clamp(j.get<float>(), min, max);
}

}  // namespace

Settings read_settings(const std::filesystem::path& file) {
    Settings settings;
    std::ifstream in(file);
    if (!in) return settings;
    const nlohmann::json document = nlohmann::json::parse(in, nullptr, false);
    if (!document.is_object()) return settings;

    for_each_setting(settings, [&](const char* section, const char* name, auto& value,
                                   auto... range) {
        const auto in_section = document.find(section);
        if (in_section == document.end() || !in_section->is_object()) return;
        const auto found = in_section->find(name);
        if (found != in_section->end()) read(*found, value, range...);
    });

    const auto keys = document.find("keys");
    if (keys != document.end()) settings.keys = *keys;
    return settings;
}

bool write_settings(const Settings& settings, const std::filesystem::path& file) {
    nlohmann::json document = {{"keys", settings.keys}};
    for_each_setting(settings,
                     [&](const char* section, const char* name, const auto& value, auto...) {
                         document[section][name] = value;
                     });
    return replace_file(file, document.dump(2) + '\n');
}

}  // namespace opente::core
