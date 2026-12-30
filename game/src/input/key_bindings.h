#pragma once

// Which keys do what. Code asks for the action a key stands for and never names
// a key itself, so the keys can be changed.

#include <SDL.h>

#include <array>
#include <optional>
#include <string>

#include <nlohmann/json.hpp>

namespace opente::input {

enum class Action {
    Back,     // close what is open, or leave the screen
    Confirm,
    MerchantMenu,  // the four side panels
    RouteMenu,
    BuildMenu,
    TechMenu,
    Pause,  // stops and restarts the game clock
    TerrainView,
    RegionView,
    EpisodeView,
    PanLeft,
    PanRight,
    PanUp,
    PanDown,
    ToggleLabels,  // the names over signposts and markets
    ToggleMerchantNames,
    QuickSave,  // the last: see `kActionCount`
};

inline constexpr int kActionCount = static_cast<int>(Action::QuickSave) + 1;

/// A key, and what has to be held with it.
struct KeyChord {
    SDL_Keycode key = SDLK_UNKNOWN;  // unknown: no key
    /// Of KMOD_SHIFT, KMOD_CTRL and KMOD_ALT, each whole or not at all.
    Uint16 mods = KMOD_NONE;

    bool empty() const { return key == SDLK_UNKNOWN; }
    bool operator==(const KeyChord&) const = default;
};

class KeyBindings {
public:
    static constexpr int kSlots = 2;  // keys an action can have

    /// A key in an action's slot.
    struct Place {
        Action action;
        int slot;
    };

    /// The default keys.
    KeyBindings() { reset(); }
    void reset();

    /// What a key event stands for. A press prefers the binding with the most
    /// modifiers that are all held; a release ignores modifiers, so that a key
    /// held for panning is still let go of if a modifier went down meanwhile.
    std::optional<Action> action(const SDL_KeyboardEvent& event) const;

    const KeyChord& chord(Action action, int slot) const {
        return chords_[index(action)][static_cast<std::size_t>(slot)];
    }
    /// Where a key is in use, if anywhere.
    std::optional<Place> holder(const KeyChord& chord) const;
    /// Puts a key in a slot, taking it from wherever it was. An empty chord
    /// clears the slot.
    void set(Action action, int slot, const KeyChord& chord);

    /// Every action's keys, by name.
    nlohmann::json to_json() const;
    /// Starts from the defaults and takes up what `j` holds; an action it does
    /// not mention keeps those of its default keys that `j` gives to no other.
    void from_json(const nlohmann::json& j);

    /// What the player sees an action called.
    static const char* label(Action action);
    /// A key as the player sees it, such as "Shift+S".
    static std::string describe(const KeyChord& chord);
    /// The modifiers of a key event, in the form a chord holds them.
    static Uint16 mod_groups(Uint16 mods);
    /// Whether an action does what an on-screen button does.
    static bool is_button(Action action);

private:
    static std::size_t index(Action action) { return static_cast<std::size_t>(action); }

    std::array<std::array<KeyChord, kSlots>, kActionCount> chords_;
};

}  // namespace opente::input
