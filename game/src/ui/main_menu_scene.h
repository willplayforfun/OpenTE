#pragma once

#include <SDL.h>

#include <string>

#include "core/scene.h"
#include "data/registry.h"
#include "render/font_cache.h"
#include "render/texture.h"
#include "ui/confirm_dialog.h"

namespace opente::ui {

/// Main startup screen — the first thing shown when the game launches.
///
/// Renders the full-screen background and the text menu buttons.
///
/// Uses SDL_RenderSetLogicalSize(1024, 768) so all coordinates match the
/// original game's 1024×768 virtual canvas. The logical size is restored to
/// 0×0 in the destructor so the next scene sees the real window dimensions.
///
/// Transition signals — check these in the main loop *between* frames (never
/// from inside a callback, to avoid destroying the scene while it is on the
/// call stack):
///   wants_new_game() → caller should show the New Game screens
///   wants_resume()   → caller should return to the game in progress
///   wants_quit()       → caller should exit
class MainMenuScene : public core::Scene {
public:
    MainMenuScene(SDL_Window* window,
                  SDL_Renderer* renderer,
                  const data::DataRegistry& registry,
                  bool game_active);
    ~MainMenuScene() override;

    bool handle_event(const SDL_Event& event) override;
    void update(float dt) override;
    void render() override;
    bool wants_quit()       const override { return wants_quit_; }
    bool wants_new_game() const            { return wants_new_game_; }
    bool wants_resume() const              { return wants_resume_; }

private:
    struct Button {
        const char* id;
        SDL_Rect    rect;      // in 1024×768 logical space
        const char* label;
        int         font_pt;
        bool        enabled;
    };

    static constexpr int kLogicalW = 1024;
    static constexpr int kLogicalH = 768;

    void render_background();
    void render_buttons();
    int  hit_button(int mx, int my) const;
    void activate(int idx);
    bool enabled(int idx) const;
    void confirm_quit();

    SDL_Window*   window_   = nullptr;
    SDL_Renderer* renderer_ = nullptr;

    render::Texture lbak_;
    const data::DataRegistry* registry_ = nullptr;
    ConfirmDialog confirm_;
    /// What the open confirmation is about.
    enum class Pending { Quit, NewGame };
    Pending pending_ = Pending::Quit;
    bool game_active_ = false;

    render::FontCache fonts_;

    int  hovered_  = -1;
    int  pressed_  = -1;
    bool wants_quit_        = false;
    bool wants_new_game_    = false;
    bool wants_resume_      = false;

    static const Button  kButtons[];
    static const int     kButtonCount;
};

}  // namespace opente::ui
