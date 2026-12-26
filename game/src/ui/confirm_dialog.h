#pragma once

#include <SDL.h>

#include <string>

#include "data/registry.h"
#include "render/font_cache.h"
#include "render/texture.h"

namespace opente::ui {

/// The original's Okay/Cancel confirmation (0x484780), centred on the
/// 1024x768 canvas.
class ConfirmDialog {
public:
    enum class Choice { None, Okay, Cancel };

    ConfirmDialog(SDL_Renderer* renderer, const data::DataRegistry& registry);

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
    Choice pressed_ = Choice::None;
};

}  // namespace opente::ui
