#include "gameplay/message_stack.h"

#include <algorithm>

#include "ui/text_layout.h"

namespace opente::gameplay {

namespace {

constexpr int kMargin = 10;  // from both edges of the free area
constexpr int kTop = 24;
// Within a message:
constexpr int kTextX = 46;
constexpr SDL_Rect kIcon = {3, 4, 32, 32};

constexpr float kSecondsShown = 15.0f;

constexpr SDL_Color kInk = {255, 255, 255, 255};
constexpr SDL_Color kOutline = {0, 0, 0, 255};

render::BitmapFont* message_font(render::FontCache& fonts) { return fonts.get("seri", 12); }

void draw_outlined(SDL_Renderer* renderer, const render::BitmapFont& font,
                   const std::string& text, int x, int baseline) {
    for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx)
            if (dx || dy) font.draw_text(renderer, text.c_str(), x + dx, baseline + dy, kOutline);
    font.draw_text(renderer, text.c_str(), x, baseline, kInk);
}

}  // namespace

void MessageStack::show(const std::string& code, const std::string& icon) {
    const std::string key = "uist.mess." + code;
    show_text(registry_->text(key, key), icon);
}

void MessageStack::show_text(const std::string& text, const std::string& icon) {
    messages_.push_back({text, "ui.d_ui.bcmi." + icon, kSecondsShown});
    // Errors sound different from every other kind of message.
    audio_->play(icon == "uerr" ? audio::Cue::Error : audio::Cue::Message);
}

void MessageStack::show_event(const std::string& text, const std::string& sprite) {
    messages_.push_back({text, sprite, kSecondsShown});
    audio_->play(audio::Cue::Event);
}

void MessageStack::update(float dt) {
    for (Message& m : messages_) m.seconds_left -= dt;
    std::erase_if(messages_, [](const Message& m) { return m.seconds_left <= 0.0f; });
}

std::vector<MessageStack::Layout> MessageStack::layout(const render::BitmapFont& font,
                                                       int left, int right) const {
    const int wrap_width = right - left - 2 * kMargin - (kTextX + 1);
    std::vector<Layout> out;
    int y = kTop;
    for (const Message& m : messages_) {
        out.push_back({y, ui::wrap_text(font, m.text, wrap_width)});
        const int text_height = static_cast<int>(out.back().lines.size()) * font.line_height();
        y += std::max(kIcon.y + kIcon.h, text_height);
    }
    return out;
}

void MessageStack::render(SDL_Renderer* renderer, render::FontCache& fonts,
                          int left, int right) const {
    const render::BitmapFont* font = message_font(fonts);
    if (!font) return;
    const int x = left + kMargin;
    const std::vector<Layout> places = layout(*font, left, right);
    for (std::size_t i = 0; i < places.size(); ++i) {
        const Layout& place = places[i];
        if (const render::Texture* icon = sprites_->get(messages_[i].icon)) {
            const SDL_Rect dst = {x + kIcon.x, place.y + kIcon.y, kIcon.w, kIcon.h};
            SDL_RenderCopy(renderer, icon->handle(), nullptr, &dst);
        }
        int baseline = place.y + font->ascender();
        if (place.lines.size() == 1)  // a single line is centred on the icon
            baseline += kIcon.y + (kIcon.h - font->line_height()) / 2;
        for (const std::string& line : place.lines) {
            draw_outlined(renderer, *font, line, x + kTextX, baseline);
            baseline += font->line_height();
        }
    }
}

bool MessageStack::click(render::FontCache& fonts, int left, int right, int x, int y) {
    const render::BitmapFont* font = message_font(fonts);
    if (!font) return false;
    const std::vector<Layout> places = layout(*font, left, right);
    for (std::size_t i = 0; i < places.size(); ++i) {
        const SDL_Point p = {x - left - kMargin, y - places[i].y};
        if (!SDL_PointInRect(&p, &kIcon)) continue;
        if (SDL_GetModState() & KMOD_SHIFT)
            messages_.clear();
        else
            messages_.erase(messages_.begin() + static_cast<std::ptrdiff_t>(i));
        audio_->play(audio::Cue::MessageDismissed);
        return true;
    }
    return false;
}

}  // namespace opente::gameplay
