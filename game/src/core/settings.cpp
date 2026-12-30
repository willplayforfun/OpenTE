#include "core/settings.h"

#include <algorithm>
#include <fstream>
#include <system_error>

namespace opente::core {

namespace {

/// Takes `j[name]` into `value` if it is there and of the right kind.
void read(const nlohmann::json& j, const char* name, bool& value) {
    const auto it = j.find(name);
    if (it != j.end() && it->is_boolean()) value = it->get<bool>();
}

void read(const nlohmann::json& j, const char* name, int& value, int min, int max) {
    const auto it = j.find(name);
    if (it != j.end() && it->is_number_integer()) value = std::clamp(it->get<int>(), min, max);
}

void read(const nlohmann::json& j, const char* name, float& value, float min, float max) {
    const auto it = j.find(name);
    if (it != j.end() && it->is_number()) value = std::clamp(it->get<float>(), min, max);
}

nlohmann::json section(const nlohmann::json& j, const char* name) {
    const auto it = j.find(name);
    return it != j.end() && it->is_object() ? *it : nlohmann::json::object();
}

}  // namespace

Settings read_settings(const std::filesystem::path& file) {
    Settings settings;
    std::ifstream in(file);
    if (!in) return settings;
    const nlohmann::json document = nlohmann::json::parse(in, nullptr, false);
    if (!document.is_object()) return settings;

    UserSettings& user = settings.user;
    const nlohmann::json u = section(document, "user");
    read(u, "sound_volume", user.sound_volume, 0, UserSettings::kMaxVolume);
    read(u, "music_volume", user.music_volume, 0, UserSettings::kMaxVolume);
    read(u, "scroll_speed", user.scroll_speed, UserSettings::kMinScrollSpeed,
         UserSettings::kMaxScrollSpeed);
    read(u, "fullscreen", user.fullscreen);
    read(u, "lock_cursor", user.lock_cursor);
    read(u, "ui_scale", user.ui_scale, UserSettings::kUiScales.front(),
         UserSettings::kUiScales.back());
    read(u, "tips", user.tips);
    read(u, "roster_after_hiring", user.roster_after_hiring);
    read(u, "close_route_after_saving", user.close_route_after_saving);
    read(u, "prevent_overload", user.prevent_overload);
    read(u, "warn_unsaved_route", user.warn_unsaved_route);
    read(u, "list_all_transporters", user.list_all_transporters);

    const nlohmann::json game = section(document, "new_game");
    read(game, "combat", settings.new_game.combat);
    read(game, "random_events", settings.new_game.random_events);
    read(game, "historical_events", settings.new_game.historical_events);

    const auto keys = document.find("keys");
    if (keys != document.end()) settings.keys = *keys;
    return settings;
}

bool write_settings(const Settings& settings, const std::filesystem::path& file) {
    const UserSettings& user = settings.user;
    const nlohmann::json document = {
        {"user",
         {{"sound_volume", user.sound_volume},
          {"music_volume", user.music_volume},
          {"scroll_speed", user.scroll_speed},
          {"fullscreen", user.fullscreen},
          {"lock_cursor", user.lock_cursor},
          {"ui_scale", user.ui_scale},
          {"tips", user.tips},
          {"roster_after_hiring", user.roster_after_hiring},
          {"close_route_after_saving", user.close_route_after_saving},
          {"prevent_overload", user.prevent_overload},
          {"warn_unsaved_route", user.warn_unsaved_route},
          {"list_all_transporters", user.list_all_transporters}}},
        {"new_game",
         {{"combat", settings.new_game.combat},
          {"random_events", settings.new_game.random_events},
          {"historical_events", settings.new_game.historical_events}}},
        {"keys", settings.keys},
    };

    // Written beside the old file and then put in its place, so that a failure
    // part way loses nothing.
    std::error_code error;
    std::filesystem::create_directories(file.parent_path(), error);
    std::filesystem::path partial = file;
    partial += ".tmp";
    {
        std::ofstream out(partial, std::ios::trunc);
        out << document.dump(2) << '\n';
        if (!out.flush()) return false;
    }
    std::filesystem::rename(partial, file, error);
    return !error;
}

}  // namespace opente::core
