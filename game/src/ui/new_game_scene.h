#pragma once

#include <SDL.h>

#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "audio/audio_system.h"
#include "core/scene.h"
#include "core/settings.h"
#include "data/registry.h"
#include "input/key_bindings.h"
#include "render/font_cache.h"
#include "render/sprite_cache.h"
#include "render/texture.h"
#include "sim/game_session.h"
#include "ui/menu_mouse.h"
#include "ui/menu_widgets.h"
#include "ui/option_list.h"
#include "ui/scroll_list.h"
#include "ui/widget.h"

namespace opente::ui {

/// The two New Game screens: the episode list, then family name and colour. Like
/// the main menu it draws on a 1024x768 logical canvas, and App polls its outcome
/// between frames.
class NewGameScene : public core::Scene {
public:
    /// `preferences` is what the game's options start as, and keeps what they
    /// are changed to; `on_changed` is called when they are. `user` says what
    /// the other families start as.
    NewGameScene(SDL_Renderer* renderer, const data::DataRegistry& registry,
                 audio::AudioSystem& audio, const input::KeyBindings& keys,
                 sim::GamePreferences& preferences, const core::UserSettings& user,
                 std::function<void()> on_changed);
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
    using Hit = MenuHit<Part>;

    Hit hit(int x, int y) const;
    void activate(const Hit& target);
    /// What a click does: two on the selected episode are the same as Select.
    void click(const Hit& target, int clicks);
    const std::string& selected_id() const;
    const data::Episode& selected_episode() const;
    Rect family_label(int index) const;
    void render_episodes();
    void render_family();
    void render_info();
    void render_options();
    /// Shows or hides the panel of the game's options.
    void show_options(bool show);
    void render_button(const std::string& label, const Rect& box, TextAlign align, Part part);
    /// Shows or hides the panel that sets up each other family.
    void show_opponents(bool show);
    /// The rows of that panel, which change with what is picked in them.
    void fill_opponents();
    void handle_opponents(const SDL_Event& event);
    void render_opponents();
    /// The other families as picked.
    std::vector<sim::Rival> rivals() const;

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
    const core::UserSettings* user_;
    OptionList opponents_;
    bool opponents_shown_ = false;
    bool open_opponents_ = false;  // its button has been clicked
    bool close_opponents_ = false;
    // By index into the episode's players: 0 for none or 1 for Modern, and a
    // difficulty.
    std::array<int, sim::Advances::kMaxFamilies> opponent_{};
    std::array<int, sim::Advances::kMaxFamilies> difficulty_{};

    std::vector<std::string> episodes_;  // ids, in list order
    Screen screen_ = Screen::Episodes;
    ScrollList list_;
    int family_ = 0;
    int colour_ = 1;

    MenuMouse<Part> mouse_{Part::Info};  // Info shows on hover, and clicks quietly
    bool wants_cancel_ = false;
    std::optional<sim::NewGameSettings> chosen_;
};

}  // namespace opente::ui
