#include "ui/advance_dialog.h"

#include <algorithm>
#include <utility>
#include <vector>

#include "render/font.h"
#include "ui/text_layout.h"

namespace opente::ui {

namespace {
constexpr SDL_Color kWhite = {255, 255, 255, 255};
constexpr SDL_Color kGold = {222, 191, 117, 255};
constexpr int kWidth = 374;
constexpr int kHeight = 433;

// Relative to the dialog's corner.
constexpr Rect kTitle = {45, 19, 277, 21};
constexpr Rect kSummary = {56, 58, 297, 42};
constexpr Rect kHeading = {24, 112, 321, 21};
constexpr Rect kBody = {24, 143, 330, 227};  // with its scrollbar
constexpr int kBodyTextW = 300;  // stops short of the right edge of the art's recess
constexpr Rect kReject = {35, 392, 126, 23};
constexpr Rect kPurchase = {195, 392, 126, 23};
}  // namespace

AdvanceDialog::AdvanceDialog(const data::DataRegistry& registry, render::SpriteCache& sprites,
                             audio::AudioSystem& audio)
    : registry_(&registry), sprites_(&sprites), audio_(&audio) {}

void AdvanceDialog::open(std::string heading, std::string summary, std::string body) {
    heading_ = std::move(heading);
    summary_ = std::move(summary);
    body_ = std::move(body);
    open_ = true;
    pressed_ = Choice::None;
    body_area_ = {};
}

Rect AdvanceDialog::at(const Rect& part) const {
    const int left = std::max(0, (canvas_.x - kWidth) / 2);
    const int top = std::max(0, (canvas_.y - kHeight) / 2);
    return {left + part.x, top + part.y, part.w, part.h};
}

AdvanceDialog::Choice AdvanceDialog::hit(int mx, int my) const {
    if (at(kPurchase).contains(mx, my)) return Choice::Purchase;
    if (at(kReject).contains(mx, my)) return Choice::Reject;
    return Choice::None;
}

AdvanceDialog::Choice AdvanceDialog::handle_event(const SDL_Event& event) {
    if (body_area_.handle_event(event, *audio_)) return Choice::None;
    if (event.type == SDL_MOUSEBUTTONDOWN && event.button.button == SDL_BUTTON_LEFT) {
        pressed_ = hit(event.button.x, event.button.y);
        if (pressed_ != Choice::None) audio_->button_down();
    } else if (event.type == SDL_MOUSEBUTTONUP && event.button.button == SDL_BUTTON_LEFT) {
        const Choice choice = hit(event.button.x, event.button.y);
        const bool clicked = choice != Choice::None && choice == pressed_;
        pressed_ = Choice::None;
        if (clicked) {
            audio_->button_up();
            open_ = false;
            return choice;
        }
    }
    return Choice::None;
}

void AdvanceDialog::render(SDL_Renderer* renderer, render::FontCache& fonts) const {
    if (!open_) return;
    dim(renderer, {0, 0, canvas_.x, canvas_.y});
    if (const render::Texture* back = sprites_->get("ui.a_ui.adva.back")) {
        const SDL_Rect dst = at({0, 0, kWidth, kHeight}).to_sdl();
        SDL_RenderCopy(renderer, back->handle(), nullptr, &dst);
    }

    render::BitmapFont* head = fonts.get("seri", 11);
    draw_line(renderer, head, registry_->text("adva.labl.titl", "A New Advance"), at(kTitle),
              kGold, true, 1);
    draw_line(renderer, head, heading_, at(kHeading), kGold, true, 1);

    const render::Texture* button = sprites_->get("ui.a_ui.adva.butt");
    const auto draw_button = [&](Choice choice, const Rect& box, const char* key) {
        const bool down = pressed_ == choice;
        // The art holds the normal and pressed frames side by side.
        const SDL_Rect src{down ? box.w : 0, 0, box.w, box.h};
        const SDL_Rect dst = box.to_sdl();
        if (button) SDL_RenderCopy(renderer, button->handle(), &src, &dst);
        const Rect label = {box.x, box.y + (down ? 1 : 0), box.w, box.h};
        draw_line(renderer, head, registry_->text(key, key), label, kGold, true, 1);
    };
    draw_button(Choice::Reject, at(kReject), "adva.labl.reje");
    draw_button(Choice::Purchase, at(kPurchase), "adva.labl.purc");

    render::BitmapFont* font = fonts.get("sans", 9);
    if (!font) return;
    const int line_h = cell_height(*font);
    const auto paragraph = [&](const std::vector<std::string>& lines, const Rect& box, int top) {
        const SDL_Rect clip = box.to_sdl();
        SDL_RenderSetClipRect(renderer, &clip);
        int y = box.y - top;
        for (const std::string& line : lines) {
            draw_line(renderer, font, line, {box.x, y, box.w, line_h}, kWhite, false, 1);
            y += line_h;
        }
        SDL_RenderSetClipRect(renderer, nullptr);
    };
    // The summary sits in the middle of its box from top to bottom.
    const std::vector<std::string> brings = wrap_text(*font, summary_, kSummary.w);
    const int spare = kSummary.h - static_cast<int>(brings.size()) * line_h;
    paragraph(brings, at(kSummary), -std::max(0, spare / 2));
    const std::vector<std::string> lines = wrap_text(*font, body_, kBodyTextW);
    body_area_.set(at(kBody), static_cast<int>(lines.size()) * line_h, line_h);
    paragraph(lines, at(kBody), body_area_.offset());
    const render::Texture* bar = sprites_->get("ui.a_ui.stdc.vscr");
    body_area_.render_bar(renderer, bar ? bar->handle() : nullptr);
}

}  // namespace opente::ui
