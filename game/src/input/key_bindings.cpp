#include "input/key_bindings.h"

#include <algorithm>

namespace opente::input {

KeyBindings::KeyBindings()
    : bindings_{
          {Action::Back, SDLK_ESCAPE},
          {Action::Confirm, SDLK_RETURN},
          {Action::Confirm, SDLK_KP_ENTER},
          {Action::MerchantMenu, SDLK_e},
          {Action::RouteMenu, SDLK_r},
          {Action::BuildMenu, SDLK_b},
          {Action::TechMenu, SDLK_t},
          {Action::Pause, SDLK_SPACE},
          {Action::TerrainView, SDLK_1},
          {Action::RegionView, SDLK_2},
          {Action::EpisodeView, SDLK_3},
          {Action::PanLeft, SDLK_LEFT},
          {Action::PanLeft, SDLK_a},
          {Action::PanRight, SDLK_RIGHT},
          {Action::PanRight, SDLK_d},
          {Action::PanUp, SDLK_UP},
          {Action::PanUp, SDLK_w},
          {Action::PanDown, SDLK_DOWN},
          {Action::PanDown, SDLK_s},
          {Action::ToggleLabels, SDLK_s, KMOD_SHIFT},
          {Action::ToggleMerchantNames, SDLK_m, KMOD_SHIFT},
          {Action::QuickSave, SDLK_q},
      } {}

std::optional<Action> KeyBindings::action(const SDL_KeyboardEvent& event) const {
    const bool press = event.type == SDL_KEYDOWN;
    std::optional<Action> plain, modified;
    for (const KeyBinding& b : bindings_) {
        if (b.key != event.keysym.sym) continue;
        if (b.mods == KMOD_NONE)
            plain = b.action;
        else if (!press || (event.keysym.mod & b.mods))
            modified = b.action;
    }
    if (press) return modified ? modified : plain;
    return plain ? plain : modified;
}

void KeyBindings::bind(Action action, SDL_Keycode key, Uint16 mods) {
    std::erase_if(bindings_,
                  [&](const KeyBinding& b) { return b.key == key && b.mods == mods; });
    bindings_.push_back({action, key, mods});
}

void KeyBindings::unbind(Action action) {
    std::erase_if(bindings_, [&](const KeyBinding& b) { return b.action == action; });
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
