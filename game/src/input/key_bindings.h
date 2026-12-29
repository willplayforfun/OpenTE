#pragma once

// Which keys do what. Code asks for the action a key stands for and never names
// a key itself, so the keys can be changed.

#include <SDL.h>

#include <optional>
#include <vector>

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
    QuickSave,
};

struct KeyBinding {
    Action action;
    SDL_Keycode key;
    Uint16 mods = KMOD_NONE;  // any one of these must be held
};

class KeyBindings {
public:
    /// The default keys.
    KeyBindings();

    /// What a key event stands for. A press prefers a binding whose modifier is
    /// held; a release ignores modifiers, so that a key held for panning is
    /// still let go of if a modifier went down meanwhile.
    std::optional<Action> action(const SDL_KeyboardEvent& event) const;

    /// Gives a key an action, taking it from any action that had it with the
    /// same modifiers. An action may have several keys.
    void bind(Action action, SDL_Keycode key, Uint16 mods = KMOD_NONE);
    /// Removes all of an action's keys.
    void unbind(Action action);
    const std::vector<KeyBinding>& all() const { return bindings_; }

    /// Whether an action does what an on-screen button does.
    static bool is_button(Action action);

private:
    std::vector<KeyBinding> bindings_;
};

}  // namespace opente::input
