#pragma once

// "A New Advance": asks whether to buy an advance that has just gone on sale.
// Nothing else responds while it is open. It sits in the middle of the screen,
// with everything behind it dimmed.

#include <SDL.h>

#include <string>

#include "audio/audio_system.h"
#include "data/registry.h"
#include "render/font_cache.h"
#include "render/sprite_cache.h"
#include "ui/button_press.h"
#include "ui/scroll_area.h"

namespace opente::ui {

class AdvanceDialog {
public:
    enum class Choice { None, Purchase, Reject };

    AdvanceDialog(const data::DataRegistry& registry, render::SpriteCache& sprites,
                  audio::AudioSystem& audio);

    /// `heading` names the advance and its price, `summary` says what it brings
    /// and `body` describes it.
    void open(std::string heading, std::string summary, std::string body);
    bool is_open() const { return open_; }
    /// The size of the UI canvas, which the dialog is centred on.
    void set_canvas(int width, int height) { canvas_ = {width, height}; }
    /// Returns the button clicked, closing the dialog; None otherwise.
    Choice handle_event(const SDL_Event& event);
    void update(float dt) { body_area_.update(dt, *audio_); }
    void render(SDL_Renderer* renderer, render::FontCache& fonts) const;

private:
    Choice hit(int mx, int my) const;
    /// A rect given relative to the dialog's corner.
    Rect at(const Rect& part) const;

    const data::DataRegistry* registry_;
    render::SpriteCache* sprites_;
    audio::AudioSystem* audio_;
    std::string heading_;
    std::string summary_;
    std::string body_;
    bool open_ = false;
    ButtonPress<Choice, Choice::None> press_;
    SDL_Point canvas_{};  // size
    mutable ScrollArea body_area_;  // its height is known once the text is wrapped
};

}  // namespace opente::ui
