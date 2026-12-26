#pragma once

#include <SDL.h>

#include <string>

#include "core/scene.h"
#include "data/registry.h"
#include "render/font_cache.h"
#include "render/texture.h"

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
///   wants_start_game() → caller should replace this scene with GameplayScene
///   wants_quit()       → caller should exit
class MainMenuScene : public core::Scene {
public:
    MainMenuScene(SDL_Window* window,
                  SDL_Renderer* renderer,
                  const data::DataRegistry& registry);
    ~MainMenuScene() override;

    bool handle_event(const SDL_Event& event) override;
    void update(float dt) override;
    void render() override;
    bool wants_quit()       const override { return wants_quit_; }
    bool wants_start_game() const          { return wants_start_game_; }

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

    /// The quit confirmation's two buttons.
    enum class Choice { None, Okay, Cancel };

    void render_confirm();
    void handle_confirm_event(const SDL_Event& event);
    static Choice confirm_hit(int mx, int my);
    void render_background();
    void render_buttons();
    int  hit_button(int mx, int my) const;
    void activate(int idx);

    SDL_Window*   window_   = nullptr;
    SDL_Renderer* renderer_ = nullptr;

    render::Texture lbak_;
    render::Texture confirm_back_;
    render::Texture confirm_button_;
    std::string confirm_title_;
    std::string confirm_text_;
    std::string okay_label_;
    std::string cancel_label_;
    bool confirming_ = false;
    Choice confirm_pressed_ = Choice::None;

    render::FontCache fonts_;

    int  hovered_  = -1;
    int  pressed_  = -1;
    bool wants_quit_        = false;
    bool wants_start_game_  = false;

    static const Button  kButtons[];
    static const int     kButtonCount;
};

}  // namespace opente::ui
