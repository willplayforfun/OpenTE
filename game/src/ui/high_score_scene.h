#pragma once

#include <SDL.h>

#include <optional>
#include <string>
#include <vector>

#include "audio/audio_system.h"
#include "core/high_scores.h"
#include "core/scene.h"
#include "data/registry.h"
#include "input/key_bindings.h"
#include "render/font_cache.h"
#include "render/sprite_cache.h"
#include "ui/hold_repeat.h"
#include "ui/widget.h"

namespace opente::ui {

/// The High Scores screen: each episode's best scores, and after an episode's
/// last year the Game Over panel, where a good enough score is entered under a
/// name. Like the main menu it draws on a 1024x768 logical canvas, and App
/// polls what it wants between frames.
class HighScoreScene : public core::Scene {
public:
    /// The score a game has just ended with.
    struct Result {
        std::string episode_id;
        int family = 0;  // the player's 1-based `play` record
        int score = 0;
    };

    /// `result` is set at game over, and not when opened from the main menu.
    HighScoreScene(SDL_Renderer* renderer, const data::DataRegistry& registry,
                   audio::AudioSystem& audio, const input::KeyBindings& keys,
                   core::HighScoreService& scores, std::optional<Result> result);
    ~HighScoreScene() override;

    bool handle_event(const SDL_Event& event) override;
    void update(float dt) override;
    void render() override;

    bool wants_main_menu() const override { return wants_main_menu_; }
    /// Continue Game, after a game over.
    bool wants_continue() const { return wants_continue_; }

private:
    enum class Part { None, Row, Up, Down, MainMenu, Continue };
    struct Hit {
        Part part = Part::None;
        int index = 0;
        bool operator==(const Hit&) const = default;
    };

    Hit hit(int x, int y) const;
    void activate(const Hit& target);
    /// Enters the new score, if there is one, on the way out.
    void leave(bool to_game);
    void type(const SDL_Event& event);
    /// Whether the player is asked for a name.
    bool naming() const { return place_.has_value() && asks_name_; }
    int last_first_row() const;

    void render_scores();
    void render_row(int y, int number, const core::HighScore& entry,
                    const data::Episode& episode);
    void render_game_over();
    void render_episodes();
    void render_button(const std::string& label, const Rect& box, int align, Part part);

    SDL_Renderer* renderer_;
    const data::DataRegistry* registry_;
    audio::AudioSystem* audio_;
    const input::KeyBindings* keys_;
    core::HighScoreService* scores_;
    render::SpriteCache sprites_;
    render::FontCache fonts_;

    std::optional<Result> result_;
    std::optional<std::size_t> place_;  // of the new score in its table
    bool asks_name_ = false;
    std::string name_;

    std::vector<std::string> episodes_;  // ids, in list order
    int selected_ = 0;
    int first_row_ = 0;

    Hit hovered_;
    Hit pressed_;
    HoldRepeat repeat_;  // of a held list arrow

    bool wants_main_menu_ = false;
    bool wants_continue_ = false;
};

}  // namespace opente::ui
