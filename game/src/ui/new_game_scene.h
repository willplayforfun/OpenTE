#pragma once

#include <SDL.h>

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "audio/audio_system.h"
#include "core/scene.h"
#include "data/registry.h"
#include "input/key_bindings.h"
#include "render/font_cache.h"
#include "render/sprite_cache.h"
#include "render/texture.h"
#include "sim/game_session.h"
#include "ui/hold_repeat.h"
#include "ui/option_list.h"
#include "ui/widget.h"

namespace opente::ui {

/// The two New Game screens: the episode list, then family name and colour. Like
/// the main menu it draws on a 1024x768 logical canvas, and App polls its outcome
/// between frames.
class NewGameScene : public core::Scene {
public:
    /// `preferences` is what the game's options start as, and keeps what they
    /// are changed to; `on_changed` is called when they are.
    NewGameScene(SDL_Renderer* renderer, const data::DataRegistry& registry,
                 audio::AudioSystem& audio, const input::KeyBindings& keys,
                 sim::GamePreferences& preferences, std::function<void()> on_changed);
    ~NewGameScene() override;

    bool handle_event(const SDL_Event& event) override;
    void update(float dt) override;
    void render() override;

    /// Cancel on the episode list.
    bool wants_cancel() const { return wants_cancel_; }
    /// Set once Begin is pressed.
    const std::optional<sim::NewGameSettings>& chosen() const { return chosen_; }

private:
    enum class Screen { Episodes, Family };
    /// What is under the mouse. Rows, families and colours carry an index.
    enum class Part {
        None, Row, Up, Down, Cancel, Info, Select, Begin, Family, Colour, Options
    };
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
    void render_options();
    /// Shows or hides the panel of the game's options.
    void show_options(bool show);
    void render_button(const std::string& label, const Rect& box, int align, Part part);

    SDL_Renderer* renderer_;
    const data::DataRegistry* registry_;
    audio::AudioSystem* audio_;
    const input::KeyBindings* keys_;
    render::SpriteCache sprites_;
    mutable render::FontCache fonts_;
    sim::GamePreferences* preferences_;
    std::function<void()> on_changed_;
    render::Texture stone_;
    OptionList options_;
    bool options_shown_ = false;
    /// The episode's information box is kept open by a click on Info; hovering
    /// over Info shows it either way.
    bool info_shown_ = false;
    bool no_opponents_ = true;  // shown ticked and fixed until there are opponents

    std::vector<std::string> episodes_;  // ids, in list order
    Screen screen_ = Screen::Episodes;
    int selected_ = 0;
    int first_row_ = 0;
    int family_ = 0;
    int colour_ = 1;

    /// Whether pressing and releasing a part makes the button sounds.
    static bool is_button(Part part);

    Hit hovered_;
    Hit pressed_;
    HoldRepeat repeat_;  // of a held list arrow
    bool wants_cancel_ = false;
    std::optional<sim::NewGameSettings> chosen_;
};

}  // namespace opente::ui
