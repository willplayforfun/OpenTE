#pragma once

// The window in which a merchant that has traded well enough is given a new
// ability: what it can do already, and two to choose between. Nothing else
// responds while it is open, and it closes only on a choice.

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

class GraduationDialog {
public:
    struct Ability {
        std::string icon;
        std::string name;
        std::string desc;
    };

    struct Content {
        std::string title;
        std::string explanation;
        std::string held_label;
        std::vector<Ability> held;  // at most three are shown
        std::string route;
        std::array<Ability, 2> offered;
        std::array<std::string, 2> hints;  // of the two buttons
    };

    GraduationDialog(render::SpriteCache& sprites, audio::AudioSystem& audio);

    void open(Content content);
    void close() { open_ = false; }
    bool is_open() const { return open_; }
    /// The size of the UI canvas, which is dimmed behind the window.
    void set_canvas(int width, int height) { canvas_ = {width, height}; }

    /// Returns which of the two was clicked; -1 otherwise.
    int handle_event(const SDL_Event& event);
    void render(SDL_Renderer* renderer, render::FontCache& fonts) const;
    /// What to say about whatever the pointer is over; empty for nothing.
    std::string hint() const;

private:
    int hit(int x, int y) const;

    render::SpriteCache* sprites_;
    audio::AudioSystem* audio_;
    Content content_;
    bool open_ = false;
    SDL_Point canvas_{};  // size
    ButtonPress<int, -1> press_;
    int hovered_ = -1;
};

}  // namespace opente::ui
