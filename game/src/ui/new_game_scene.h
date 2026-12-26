#pragma once

#include <SDL.h>

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "core/scene.h"
#include "data/registry.h"
#include "gameplay/view_common.h"
#include "render/font_cache.h"
#include "sim/game_session.h"
#include "ui/widget.h"

namespace opente::ui {

/// The original's two New Game screens (`TNewGame`, constructor 0x489fd0): the
/// episode list, then family name and colour. Like the main menu it draws on a
/// 1024x768 logical canvas, and App polls its outcome between frames.
class NewGameScene : public core::Scene {
public:
    NewGameScene(SDL_Renderer* renderer, const data::DataRegistry& registry);
    ~NewGameScene() override;

    bool handle_event(const SDL_Event& event) override;
    void update(float /*dt*/) override {}
    void render() override;

    /// Cancel on the episode list.
    bool wants_cancel() const { return wants_cancel_; }
    /// Set once Begin is pressed.
    const std::optional<sim::NewGameSettings>& chosen() const { return chosen_; }

private:
    enum class Screen { Episodes, Family };
    /// What is under the mouse. Rows, families and colours carry an index.
    enum class Part { None, Row, Up, Down, Cancel, Info, Select, Begin, Family, Colour };
    struct Hit {
        Part part = Part::None;
        int index = 0;
        bool operator==(const Hit&) const = default;
    };

    Hit hit(int x, int y) const;
    void activate(const Hit& target);
    const data::Episode& selected_episode() const;
    Rect family_label(int index) const;
    void render_episodes();
    void render_family();
    void render_info();
    void render_button(const std::string& label, const Rect& box, int align, Part part);
    void draw_art(const std::string& id, int x, int y);

    SDL_Renderer* renderer_;
    const data::DataRegistry* registry_;
    gameplay::SpriteCache sprites_;
    mutable render::FontCache fonts_;

    std::vector<std::string> episodes_;  // ids, in list order
    Screen screen_ = Screen::Episodes;
    int selected_ = 0;
    int first_row_ = 0;
    int family_ = 0;
    int colour_ = 1;

    Hit hovered_;
    Hit pressed_;
    bool wants_cancel_ = false;
    std::optional<sim::NewGameSettings> chosen_;
};

}  // namespace opente::ui
