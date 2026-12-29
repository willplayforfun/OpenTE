#include "ui/combat_dialog.h"

#include <algorithm>
#include <utility>

#include "render/font.h"
#include "ui/palette.h"
#include "ui/sprite_draw.h"
#include "ui/text_layout.h"

namespace opente::ui {

namespace {

constexpr SDL_Color kRed = {251, 40, 46, 255};

// The window; the rects below are relative to its corner.
constexpr Rect kWindow = {0, 0, 572, 339};
constexpr Rect kTitle = {86, 17, 409, 22};
// The dark inset of the background, less a margin at the sides.
constexpr Rect kDescription = {27, 69, 518, 47};
constexpr Rect kCargoLabel = {20, 127, 269, 19};
constexpr SDL_Point kCargo = {20, 152};
constexpr std::array<int, 10> kCargoX = {0, 26, 52, 78, 104, 131, 157, 183, 209, 235};
constexpr int kCargoRowH = 26;
constexpr int kCargoIcon = 23;
constexpr Rect kGuardsLabel = {296, 127, 153, 19};
constexpr SDL_Point kGuards = {454, 126};
constexpr std::array<int, 4> kGuardX = {0, 27, 54, 81};
constexpr Rect kBanditsLabel = {317, 165, 232, 19};  // the width of the strip below
constexpr SDL_Point kBandits = {317, 186};
constexpr std::array<int, 8> kBanditX = {0, 31, 62, 93, 125, 156, 187, 218};
constexpr int kSlotW = 14;
constexpr Rect kResult = {8, 232, 561, 73};
constexpr Rect kClose = {472, 304, 81, 23};

// In the order of Content::options.
constexpr std::array<Rect, 4> kButtons = {
    {{18, 249, 31, 29}, {18, 288, 31, 29}, {283, 249, 31, 29}, {283, 288, 31, 29}}};
constexpr std::array<Rect, 4> kLabels = {
    {{54, 249, 203, 19}, {54, 287, 203, 19}, {319, 249, 202, 19}, {319, 287, 202, 19}}};
constexpr std::array<Rect, 4> kOdds = {
    {{54, 266, 203, 17}, {54, 303, 203, 18}, {319, 265, 202, 18}, {319, 303, 202, 18}}};

/// A sprite at its own size, in the middle of a box from side to side.
void draw_in(SDL_Renderer* renderer, render::SpriteCache& sprites, const std::string& id,
             int x, int y, int width) {
    const render::Texture* texture = sprites.get(id);
    if (!texture) return;
    blit(renderer, sprites, id, x + (width - texture->width()) / 2, y);
}

}  // namespace

CombatDialog::CombatDialog(render::SpriteCache& sprites, audio::AudioSystem& audio)
    : sprites_(&sprites), audio_(&audio) {}

void CombatDialog::open(Content content) {
    content_ = std::move(content);
    result_.clear();
    open_ = true;
    pressed_ = Click::None;
}

void CombatDialog::show_result(std::string result, std::string close_label) {
    result_ = std::move(result);
    close_label_ = std::move(close_label);
    pressed_ = Click::None;
}

Rect CombatDialog::at(const Rect& part) const {
    const int left = std::max(0, (canvas_.x - kWindow.w) / 2);
    const int top = std::max(0, (canvas_.y - kWindow.h) / 2);
    return {left + part.x, top + part.y, part.w, part.h};
}

CombatDialog::Click CombatDialog::hit(int x, int y) const {
    if (resolved()) return at(kClose).contains(x, y) ? Click::Close : Click::None;
    for (std::size_t i = 0; i < kButtons.size(); ++i)
        if (content_.options[i].offered && at(kButtons[i]).contains(x, y))
            return static_cast<Click>(i);
    return Click::None;
}

CombatDialog::Click CombatDialog::handle_event(const SDL_Event& event) {
    if (event.type == SDL_MOUSEBUTTONDOWN && event.button.button == SDL_BUTTON_LEFT) {
        pressed_ = hit(event.button.x, event.button.y);
        if (pressed_ != Click::None) audio_->button_down();
    } else if (event.type == SDL_MOUSEBUTTONUP && event.button.button == SDL_BUTTON_LEFT) {
        const Click click = hit(event.button.x, event.button.y);
        const bool clicked = click != Click::None && click == pressed_;
        pressed_ = Click::None;
        if (clicked) {
            audio_->button_up();
            return click;
        }
    }
    return Click::None;
}

void CombatDialog::render(SDL_Renderer* renderer, render::FontCache& fonts) const {
    if (!open_) return;
    dim(renderer, {0, 0, canvas_.x, canvas_.y});
    const Rect window = at(kWindow);
    blit(renderer, *sprites_, "ui.a_ui.comb.back", window.x, window.y);

    const auto line = [&](const char* face, int size, const std::string& text,
                          const Rect& box, SDL_Color color, bool centred) {
        draw_line(renderer, fonts.get(face, size), text, at(box), color, centred, 1);
    };
    line("seri", 11, content_.title, kTitle, kGold, true);
    // Who met what and where, wrapped to the inset and in the middle of it, in
    // the largest face that fits.
    for (const int size : {10, 9, 8}) {
        render::BitmapFont* font = fonts.get("sans", size);
        if (!font) continue;
        std::vector<std::string> lines = wrap_text(*font, content_.met, kDescription.w);
        for (std::string& text : wrap_text(*font, content_.where, kDescription.w))
            lines.push_back(std::move(text));
        const int line_h = cell_height(*font);
        const int height = line_h * static_cast<int>(lines.size());
        if (height > kDescription.h && size > 8) continue;
        const Rect box = at(kDescription);
        int y = box.y + (box.h - height) / 2;
        for (const std::string& text : lines) {
            draw_line(renderer, font, text, {box.x, y, box.w, line_h}, kWhite, true, 1);
            y += line_h;
        }
        break;
    }
    line("sans", 11, content_.cargo_label, kCargoLabel, kGold, false);
    line("sans", 11, content_.guards_label, kGuardsLabel, kGold, false);
    line("sans", 11, content_.bandits_label, kBanditsLabel, kRed, true);

    const std::size_t squares = std::min(content_.cargo.size(), 2 * kCargoX.size());
    for (std::size_t i = 0; i < squares; ++i) {
        const int x = window.x + kCargo.x + kCargoX[i % kCargoX.size()];
        const int y = window.y + kCargo.y +
                      static_cast<int>(i / kCargoX.size()) * kCargoRowH;
        draw_in(renderer, *sprites_, content_.cargo[i], x, y + 1, kCargoIcon);
    }

    // A strip of places, each filled from the left.
    const auto strip = [&](const std::vector<std::string>& icons, SDL_Point corner,
                           const auto& places) {
        for (std::size_t i = 0; i < places.size(); ++i) {
            const int x = window.x + corner.x + places[i];
            const int y = window.y + corner.y;
            blit(renderer, *sprites_, "ui.d_ui.guar.slot", x, y);
            if (i < icons.size()) draw_in(renderer, *sprites_, icons[i], x, y, kSlotW);
        }
    };
    strip(content_.guards, kGuards, kGuardX);
    strip(content_.bandits, kBandits, kBanditX);

    if (resolved()) {
        if (render::BitmapFont* font = fonts.get("sans", 10)) {
            const Rect box = at(kResult);
            const int line_h = cell_height(*font);
            int y = box.y;
            for (const std::string& text : wrap_text(*font, result_, box.w)) {
                draw_line(renderer, font, text, {box.x, y, box.w, line_h}, kWhite, true, 1);
                y += line_h;
            }
        }
        const bool down = pressed_ == Click::Close;
        blit_frame(renderer, *sprites_, "ui.a_ui.stdc.wbut", down, at(kClose));
        draw_line(renderer, fonts.get("sans", 11), close_label_,
                  shifted(at(kClose), 0, down), kTan, true, 1);
        return;
    }

    for (std::size_t i = 0; i < kButtons.size(); ++i) {
        const Option& option = content_.options[i];
        if (!option.offered) continue;
        const bool down = pressed_ == static_cast<Click>(i);
        blit_frame(renderer, *sprites_, "ui.a_ui.stdc.lbut", down, at(kButtons[i]));
        line("sans", 11, option.label, kLabels[i], kWhite, false);
        line("sans", 8, option.odds, kOdds[i], kGold, false);
    }
}

}  // namespace opente::ui
