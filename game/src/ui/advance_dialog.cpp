#include "ui/advance_dialog.h"

#include <utility>
#include <vector>

#include "render/font.h"
#include "ui/text_layout.h"

namespace opente::ui {

namespace {
constexpr SDL_Color kWhite = {255, 255, 255, 255};
constexpr SDL_Color kGold = {222, 191, 117, 255};
constexpr SDL_Rect kDialog = {64, 8, 374, 433};

constexpr Rect in_dialog(int x, int y, int w, int h) {
    return {kDialog.x + x, kDialog.y + y, w, h};
}
constexpr Rect kTitle = in_dialog(45, 19, 277, 21);
constexpr Rect kSummary = in_dialog(58, 56, 297, 42);
constexpr Rect kHeading = in_dialog(24, 112, 321, 21);
constexpr Rect kBody = in_dialog(24, 143, 330, 227);
constexpr Rect kReject = in_dialog(35, 392, 126, 23);
constexpr Rect kPurchase = in_dialog(195, 392, 126, 23);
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

AdvanceDialog::Choice AdvanceDialog::hit(int mx, int my) {
    if (kPurchase.contains(mx, my)) return Choice::Purchase;
    if (kReject.contains(mx, my)) return Choice::Reject;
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
    if (const render::Texture* back = sprites_->get("ui.a_ui.adva.back"))
        SDL_RenderCopy(renderer, back->handle(), nullptr, &kDialog);

    render::BitmapFont* head = fonts.get("seri", 11);
    draw_line(renderer, head, registry_->text("adva.labl.titl", "A New Advance"), kTitle,
              kGold, true, 1);
    draw_line(renderer, head, heading_, kHeading, kGold, true, 1);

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
    draw_button(Choice::Reject, kReject, "adva.labl.reje");
    draw_button(Choice::Purchase, kPurchase, "adva.labl.purc");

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
    paragraph(wrap_text(*font, summary_, kSummary.w), kSummary, 0);
    const std::vector<std::string> lines =
        wrap_text(*font, body_, kBody.w - ScrollArea::kBarW - 2);
    body_area_.set(kBody, static_cast<int>(lines.size()) * line_h, line_h);
    paragraph(lines, kBody, body_area_.offset());
    const render::Texture* bar = sprites_->get("ui.a_ui.stdc.vscr");
    body_area_.render_bar(renderer, bar ? bar->handle() : nullptr);
}

}  // namespace opente::ui
