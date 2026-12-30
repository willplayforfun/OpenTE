#pragma once

#include <SDL.h>

#include <functional>
#include <string>

#include "audio/audio_system.h"
#include "core/scene.h"
#include "core/settings.h"
#include "data/registry.h"
#include "input/key_bindings.h"
#include "render/font_cache.h"
#include "render/texture.h"
#include "ui/confirm_dialog.h"
#include "ui/options_menu.h"

namespace opente::ui {

/// Main startup screen — the first thing shown when the game launches.
///
/// Renders the full-screen background and the text menu buttons.
///
/// Lays everything out on a 1024×768 canvas through SDL_RenderSetLogicalSize,
/// so it scales with the window. The logical size is restored to 0×0 in the destructor so the next scene sees the real window dimensions.
///
/// Transition signals — check these in the main loop *between* frames (never
/// from inside a callback, to avoid destroying the scene while it is on the
/// call stack):
///   wants_new_game() → caller should show the New Game screens
///   wants_resume()   → caller should return to the game in progress
///   wants_quit()       → caller should exit
class MainMenuScene : public core::Scene {
public:
    MainMenuScene(SDL_Renderer* renderer,
                  const data::DataRegistry& registry,
                  audio::AudioSystem& audio,
                  input::KeyBindings& keys,
                  core::UserSettings& settings,
                  std::function<void()> on_settings_changed,
                  bool game_active);
    ~MainMenuScene() override;

    bool handle_event(const SDL_Event& event) override;
    void update(float dt) override;
    void render() override;
    bool wants_quit()       const override { return wants_quit_; }
    bool wants_new_game() const            { return wants_new_game_; }
    bool wants_resume() const              { return wants_resume_; }
    bool wants_load() const                { return wants_load_; }
    bool wants_save() const                { return wants_save_; }
    bool wants_high_scores() const         { return wants_high_scores_; }

private:
    struct Button {
        const char* id;
        SDL_Rect    rect;      // in 1024×768 logical space
        const char* label;
        int         font_pt;
        bool        enabled;
    };

    void render_background();
    void render_buttons();
    int  hit_button(int mx, int my) const;
    void activate(int idx);
    bool enabled(int idx) const;
    void confirm_quit();
    /// Asks before the game in progress is given up.
    void confirm_abandon();

    SDL_Renderer* renderer_ = nullptr;

    render::Texture lbak_;
    /// The background with its right side shaded, behind the options.
    render::Texture dark_;
    const data::DataRegistry* registry_ = nullptr;
    ConfirmDialog confirm_;
    audio::AudioSystem* audio_ = nullptr;
    const input::KeyBindings* keys_ = nullptr;
    /// What the open confirmation is about.
    enum class Pending { Quit, NewGame, LoadGame };
    Pending pending_ = Pending::Quit;
    bool game_active_ = false;

    render::FontCache fonts_;
    /// Takes the buttons' place while it is open.
    OptionsMenu options_;

    int  hovered_  = -1;
    int  pressed_  = -1;
    bool wants_quit_        = false;
    bool wants_new_game_    = false;
    bool wants_resume_      = false;
    bool wants_load_        = false;
    bool wants_save_        = false;
    bool wants_high_scores_ = false;

    static const Button  kButtons[];
    static const int     kButtonCount;
};

}  // namespace opente::ui
