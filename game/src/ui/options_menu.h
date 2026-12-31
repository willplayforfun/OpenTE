#pragma once

// The options screen of the main menu: the sections as buttons down the right,
// and the chosen one's settings on a panel over the rest of the screen.

#include <SDL.h>

#include <functional>
#include <string>

#include "audio/audio_system.h"
#include "core/settings.h"
#include "data/registry.h"
#include "input/key_bindings.h"
#include "render/font_cache.h"
#include "render/texture.h"
#include "ui/button_press.h"
#include "ui/confirm_dialog.h"
#include "ui/menu_widgets.h"
#include "ui/option_list.h"

namespace opente::ui {

/// Lays itself out on the main menu's 1024x768 canvas.
class OptionsMenu {
public:
    /// `on_changed` is called after any setting or key has changed, to put it
    /// into effect and keep it.
    OptionsMenu(SDL_Renderer* renderer, const data::DataRegistry& registry,
                audio::AudioSystem& audio, input::KeyBindings& keys, core::UserSettings& settings,
                render::FontCache& fonts, std::function<void()> on_changed);

    void open();
    bool is_open() const { return open_; }

    void handle_event(const SDL_Event& event);
    void update(float dt);
    void render();

private:
    enum class Section { None, Interface, Audio, Controls };

    /// The buttons that are not rows of the list: the sections and Back down the
    /// right, the two under the key list, and from `kFirstSlot` the key slots.
    enum Button { kNone = -1, kInterface, kAudio, kControls, kBack, kReset, kCancelCapture,
                  kFirstSlot };

    /// The section a button down the right opens; `None` for Back.
    static Section section_of(int button);
    static const char* title_of(int button);

    void show(Section section);
    /// Back a step: from a section to the choice of them, then out.
    void back();
    int hit(int x, int y) const;
    Rect button_rect(int button) const;
    bool button_shown(int button) const;
    void activate(int button);
    /// Gives the slot being captured a key, asking first if it is in use.
    void capture(const SDL_KeyboardEvent& event);
    void assign(input::Action action, int slot, const input::KeyChord& chord);
    void changed();
    void render_keys();

    SDL_Renderer* renderer_;
    const data::DataRegistry* registry_;
    audio::AudioSystem* audio_;
    input::KeyBindings* keys_;
    core::UserSettings* settings_;
    render::FontCache* fonts_;
    std::function<void()> on_changed_;

    render::Texture stone_;
    OptionList list_;
    ConfirmDialog confirm_;
    std::function<void()> confirmed_;  // what the open question is about

    bool open_ = false;
    Section section_ = Section::None;
    ButtonPress<int, kNone> press_;
    int hovered_ = kNone;
    int ui_scale_choice_ = 0;  // the UI scale's place in `UserSettings::kUiScales`
    int opponent_choice_ = 0;  // 0 for no default opponent, 1 for Modern
    int capturing_ = kNone;  // the key slot waiting for a key
    std::string hint_;       // why the last key was not taken
};

}  // namespace opente::ui
