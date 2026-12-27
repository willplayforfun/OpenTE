#include "gameplay/signpost_window.h"

#include <algorithm>
#include <utility>

#include "render/font_cache.h"
#include "ui/text_layout.h"

namespace opente::gameplay {

namespace {

constexpr int kWidth = 266;
constexpr int kHeight = 188;

constexpr SDL_Color kWhite = {255, 255, 255, 255};
constexpr SDL_Color kGold = {252, 193, 66, 255};
constexpr SDL_Color kDarkShadow = {63, 56, 48, 255};
constexpr SDL_Color kGreyShadow = {128, 128, 128, 255};

void draw_centered(SDL_Renderer* renderer, render::BitmapFont* font,
                   const std::string& text, const ui::Rect& box, SDL_Color color,
                   SDL_Color shadow, int dy = 0) {
    if (!font || text.empty()) return;
    const int x = box.x + (box.w - font->measure_rich_text(text.c_str())) / 2;
    const int baseline = box.y + (box.h - ui::cell_height(*font)) / 2 + font->ascender() + dy;
    font->draw_rich_text_shadowed(renderer, text.c_str(), x, baseline, color, shadow, 1, 1);
}

}  // namespace

SignpostWindow::SignpostWindow(render::SpriteCache& sprites, audio::AudioSystem& audio,
                               Content content, SDL_Point anchor)
    : sprites_(&sprites),
      audio_(&audio),
      content_(std::move(content)),
      position_{anchor.x - kWidth / 2, anchor.y - kHeight / 2} {}

void SignpostWindow::layout(ui::Rect canvas) {
    canvas_ = canvas;
    position_.x = std::clamp(position_.x, 0, std::max(0, canvas.w - kWidth));
    position_.y = std::clamp(position_.y, 0, std::max(0, canvas.h - kHeight));
    bounds_ = {position_.x, position_.y, kWidth, kHeight};
}

ui::Rect SignpostWindow::at(int x, int y, int w, int h) const {
    return {bounds_.x + x, bounds_.y + y, w, h};
}

SignpostWindow::Button SignpostWindow::button_at(int x, int y) const {
    if (at(225, 12, 28, 27).contains(x, y)) return Button::Close;
    if (at(15, 155, 226, 24).contains(x, y)) return Button::Switch;
    return Button::None;
}

/// Button art holds its frames side by side, each the size of the button.
void SignpostWindow::draw_frame(SDL_Renderer* renderer, const std::string& sprite,
                                const ui::Rect& box, int frame) const {
    const render::Texture* texture = sprites_->get(sprite);
    if (!texture) return;
    const SDL_Rect src{frame * box.w, 0, box.w, box.h};
    const SDL_Rect dst = box.to_sdl();
    SDL_RenderCopy(renderer, texture->handle(), &src, &dst);
}

void SignpostWindow::render(SDL_Renderer* renderer, ui::FontCache& fonts) const {
    if (const render::Texture* back = sprites_->get("ui.a_ui.sign.back")) {
        const SDL_Rect dst = bounds_.to_sdl();
        SDL_RenderCopy(renderer, back->handle(), nullptr, &dst);
    }
    draw_centered(renderer, fonts.get("seri", 11), content_.title, at(28, 13, 200, 20),
                  kGold, kDarkShadow);
    draw_frame(renderer, "ui.a_ui.stdc.quit", at(225, 12, 28, 27),
               pressed_ == Button::Close ? 1 : 0);

    if (render::BitmapFont* font = fonts.get("sans", 9)) {
        const ui::Rect box = at(7, 45, 249, 44);
        const std::vector<std::string> lines = ui::wrap_text(*font, content_.desc, box.w);
        const int cell = ui::cell_height(*font);
        int y = box.y + (box.h - cell * static_cast<int>(lines.size())) / 2;
        for (const std::string& line : lines) {
            draw_centered(renderer, font, line, {box.x, y, box.w, cell}, kWhite, kDarkShadow);
            y += cell;
        }
        draw_centered(renderer, font, content_.combat, at(17, 96, 221, 19), kGold,
                      kDarkShadow);
    }

    const bool down = pressed_ == Button::Switch;
    draw_frame(renderer, "ui.a_ui.sign.butt", at(15, 155, 226, 24), down ? 1 : 0);
    draw_centered(renderer, fonts.get("sans", 10), content_.button, at(15, 155, 226, 24),
                  kWhite, kGreyShadow, down ? 1 : 0);
}

bool SignpostWindow::handle_event(const SDL_Event& e) {
    switch (e.type) {
        case SDL_MOUSEBUTTONDOWN:
            if (!bounds_.contains(e.button.x, e.button.y)) return false;
            if (e.button.button == SDL_BUTTON_LEFT) {
                pressed_ = button_at(e.button.x, e.button.y);
                if (pressed_ != Button::None) audio_->button_down();
                // Anywhere but a button picks the window up.
                dragging_ = pressed_ == Button::None;
                grab_ = {e.button.x - bounds_.x, e.button.y - bounds_.y};
            }
            return true;
        case SDL_MOUSEMOTION:
            if (!dragging_) return false;
            position_ = {e.motion.x - grab_.x, e.motion.y - grab_.y};
            layout(canvas_);
            return true;
        case SDL_MOUSEBUTTONUP:
            if (e.button.button == SDL_BUTTON_LEFT && dragging_) {
                dragging_ = false;
                return true;
            }
            if (e.button.button == SDL_BUTTON_LEFT && pressed_ != Button::None) {
                if (button_at(e.button.x, e.button.y) == pressed_) {
                    audio_->button_up();
                    close_requested_ = true;
                    switch_requested_ = pressed_ == Button::Switch;
                }
                pressed_ = Button::None;
                return true;
            }
            return bounds_.contains(e.button.x, e.button.y);
        default:
            return false;
    }
}

}  // namespace opente::gameplay
