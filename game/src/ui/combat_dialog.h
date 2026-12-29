#pragma once

// The encounter with bandits: the two parties, the cargo at stake and the ways
// out, and afterwards what came of it. Nothing else responds while it is open.

#include <SDL.h>

#include <array>
#include <string>
#include <vector>

#include "audio/audio_system.h"
#include "render/font_cache.h"
#include "render/sprite_cache.h"
#include "ui/button_press.h"
#include "ui/widget.h"

namespace opente::ui {

class CombatDialog {
public:
    /// The ways out in the order of `Content::options`, then closing.
    enum class Click { None = -1, Fight, Parley, Flee, Abandon, Close };

    struct Option {
        std::string label;
        std::string odds;
        bool offered = true;  // otherwise neither button nor text is shown
    };

    struct Content {
        std::string title;
        std::string met;    // who met what
        std::string where;  // and where
        std::string cargo_label;
        std::string guards_label;
        std::string bandits_label;
        std::vector<std::string> cargo;    // an icon for each unit
        std::vector<std::string> guards;   // an icon for each guard
        std::vector<std::string> bandits;  // an icon for each bandit
        std::array<Option, 4> options;
    };

    CombatDialog(render::SpriteCache& sprites, audio::AudioSystem& audio);

    void open(Content content);
    /// Replaces the ways out with what came of the one taken.
    void show_result(std::string result, std::string close_label);
    void close() { open_ = false; }
    bool is_open() const { return open_; }
    /// The size of the UI canvas, which the window is centred on.
    void set_canvas(int width, int height) { canvas_ = {width, height}; }

    /// Returns the button clicked; None otherwise.
    Click handle_event(const SDL_Event& event);
    void render(SDL_Renderer* renderer, render::FontCache& fonts) const;

private:
    Click hit(int x, int y) const;
    /// A rect given relative to the window's corner.
    Rect at(const Rect& part) const;
    bool resolved() const { return !result_.empty(); }

    render::SpriteCache* sprites_;
    audio::AudioSystem* audio_;
    Content content_;
    std::string result_;
    std::string close_label_;
    bool open_ = false;
    SDL_Point canvas_{};  // size
    ButtonPress<Click, Click::None> press_;
};

}  // namespace opente::ui
