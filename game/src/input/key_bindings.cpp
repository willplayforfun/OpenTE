#include "input/key_bindings.h"

#include <bit>

namespace opente::input {

namespace {

struct Info {
    const char* id;  // in the settings file
    const char* label;
    KeyChord keys[KeyBindings::kSlots];  // the defaults
};

/// In the order of `Action`.
const Info kActions[] = {
    {"back", "Back / close", {{SDLK_ESCAPE}}},
    {"confirm", "Confirm", {{SDLK_RETURN}, {SDLK_KP_ENTER}}},
    {"merchant_menu", "Merchants panel", {{SDLK_e}}},
    {"route_menu", "Routes panel", {{SDLK_r}}},
    {"build_menu", "Construction panel", {{SDLK_b}}},
    {"tech_menu", "Advances panel", {{SDLK_t}}},
    {"pause", "Pause", {{SDLK_SPACE}}},
    {"terrain_view", "Terrain map", {{SDLK_1}}},
    {"region_view", "Region map", {{SDLK_2}}},
    {"episode_view", "Episode map", {{SDLK_3}}},
    {"pan_left", "Scroll left", {{SDLK_LEFT}, {SDLK_a}}},
    {"pan_right", "Scroll right", {{SDLK_RIGHT}, {SDLK_d}}},
    {"pan_up", "Scroll up", {{SDLK_UP}, {SDLK_w}}},
    {"pan_down", "Scroll down", {{SDLK_DOWN}, {SDLK_s}}},
    {"toggle_labels", "Show market names", {{SDLK_s, KMOD_SHIFT}}},
    {"toggle_merchant_names", "Show merchant names", {{SDLK_m, KMOD_SHIFT}}},
    {"quick_save", "Quick save", {{SDLK_q}}},
};
static_assert(sizeof(kActions) / sizeof(kActions[0]) == kActionCount);

struct Modifier {
    Uint16 mask;
    const char* name;
};
const Modifier kModifiers[] = {{KMOD_CTRL, "Ctrl"}, {KMOD_ALT, "Alt"}, {KMOD_SHIFT, "Shift"}};

/// Whether every modifier a chord asks for is down.
bool held(Uint16 wanted, Uint16 down) {
    for (const Modifier& m : kModifiers)
        if ((wanted & m.mask) && !(down & m.mask)) return false;
    return true;
}

}  // namespace

void KeyBindings::reset() {
    for (int a = 0; a < kActionCount; ++a)
        for (int slot = 0; slot < kSlots; ++slot) chords_[a][slot] = kActions[a].keys[slot];
}

std::optional<Action> KeyBindings::action(const SDL_KeyboardEvent& event) const {
    const bool press = event.type == SDL_KEYDOWN;
    std::optional<Action> plain, modified;
    int most = 0;  // modifiers of the best modified match
    for (int a = 0; a < kActionCount; ++a) {
        for (const KeyChord& chord : chords_[a]) {
            if (chord.empty() || chord.key != event.keysym.sym) continue;
            if (chord.mods == KMOD_NONE) {
                plain = static_cast<Action>(a);
                continue;
            }
            if (press && !held(chord.mods, event.keysym.mod)) continue;
            const int count = std::popcount(static_cast<unsigned>(chord.mods));
            if (count > most) {
                most = count;
                modified = static_cast<Action>(a);
            }
        }
    }
    if (press) return modified ? modified : plain;
    return plain ? plain : modified;
}

std::optional<KeyBindings::Place> KeyBindings::holder(const KeyChord& chord) const {
    if (chord.empty()) return std::nullopt;
    for (int a = 0; a < kActionCount; ++a)
        for (int slot = 0; slot < kSlots; ++slot)
            if (chords_[a][slot] == chord) return Place{static_cast<Action>(a), slot};
    return std::nullopt;
}

void KeyBindings::set(Action action, int slot, const KeyChord& chord) {
    while (const std::optional<Place> used = holder(chord))
        chords_[index(used->action)][used->slot] = {};
    chords_[index(action)][slot] = chord;
}

nlohmann::json KeyBindings::to_json() const {
    nlohmann::json out = nlohmann::json::object();
    for (int a = 0; a < kActionCount; ++a) {
        nlohmann::json keys = nlohmann::json::array();
        for (const KeyChord& chord : chords_[a])
            keys.push_back({{"key", chord.empty() ? "" : SDL_GetKeyName(chord.key)},
                            {"mods", chord.mods}});
        out[kActions[a].id] = std::move(keys);
    }
    return out;
}

void KeyBindings::from_json(const nlohmann::json& j) {
    reset();
    if (!j.is_object()) return;
    std::array<bool, kActionCount> given{};
    for (int a = 0; a < kActionCount; ++a) {
        const auto keys = j.find(kActions[a].id);
        if (keys == j.end() || !keys->is_array()) continue;
        given[a] = true;
        for (int slot = 0; slot < kSlots; ++slot) {
            KeyChord chord;
            if (slot < static_cast<int>(keys->size()) && (*keys)[slot].is_object()) {
                const nlohmann::json& entry = (*keys)[slot];
                const auto name = entry.find("key");
                const auto mods = entry.find("mods");
                if (name != entry.end() && name->is_string())
                    chord.key = SDL_GetKeyFromName(name->get<std::string>().c_str());
                if (!chord.empty() && mods != entry.end() && mods->is_number_unsigned())
                    chord.mods = mod_groups(mods->get<Uint16>());
            }
            chords_[a][slot] = chord;
        }
    }
    // A default must not share a key with one the player chose.
    for (int a = 0; a < kActionCount; ++a) {
        if (given[a]) continue;
        for (KeyChord& chord : chords_[a])
            for (int other = 0; other < kActionCount; ++other)
                for (const KeyChord& taken : chords_[other])
                    if (given[other] && taken == chord) chord = {};
    }
}

const char* KeyBindings::label(Action action) { return kActions[index(action)].label; }

std::string KeyBindings::describe(const KeyChord& chord) {
    if (chord.empty()) return "";
    std::string out;
    for (const Modifier& m : kModifiers)
        if (chord.mods & m.mask) out += std::string(m.name) + "+";
    return out + SDL_GetKeyName(chord.key);
}

Uint16 KeyBindings::mod_groups(Uint16 mods) {
    Uint16 out = KMOD_NONE;
    for (const Modifier& m : kModifiers)
        if (mods & m.mask) out |= m.mask;
    return out;
}

bool KeyBindings::is_button(Action action) {
    switch (action) {
    case Action::Back:
    case Action::Confirm:
    case Action::MerchantMenu:
    case Action::RouteMenu:
    case Action::BuildMenu:
    case Action::TechMenu:
    case Action::Pause:
    case Action::TerrainView:
    case Action::RegionView:
    case Action::EpisodeView:
        return true;
    case Action::PanLeft:
    case Action::PanRight:
    case Action::PanUp:
    case Action::PanDown:
    case Action::ToggleLabels:
    case Action::ToggleMerchantNames:
    case Action::QuickSave:
        break;
    }
    return false;
}

}  // namespace opente::input
