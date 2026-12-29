#pragma once

#include <SDL.h>

#include <string>

#include "audio/audio_system.h"
#include "data/registry.h"
#include "input/key_bindings.h"
#include "render/font_cache.h"
#include "render/texture.h"
#include "ui/button_press.h"

namespace opente::ui {

/// An Okay/Cancel question, centred on the 1024x768 canvas.
class ConfirmDialog {
public:
    enum class Choice { None, Okay, Cancel };

    ConfirmDialog(SDL_Renderer* renderer, const data::DataRegistry& registry,
                  audio::AudioSystem& audio, const input::KeyBindings& keys);

    void open(std::string title, std::string body);
    void close();
    bool is_open() const { return open_; }
    /// Returns the button clicked, closing the dialog; None otherwise.
    Choice handle_event(const SDL_Event& event);
    void render(SDL_Renderer* renderer, render::FontCache& fonts) const;

private:
    static Choice hit(int mx, int my);

    render::Texture back_;
    render::Texture button_;
    std::string okay_label_;
    std::string cancel_label_;
    std::string title_;
    std::string body_;
    bool open_ = false;
    ButtonPress<Choice, Choice::None> press_;
    audio::AudioSystem* audio_;
    const input::KeyBindings* keys_;
};

}  // namespace opente::ui
