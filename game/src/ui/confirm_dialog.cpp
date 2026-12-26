#include "ui/confirm_dialog.h"

#include <sstream>
#include <utility>
#include <vector>

#include "render/font.h"

namespace opente::ui {

namespace {
constexpr SDL_Color kShadow = {0, 0, 0, 255};
// COLORREF 0x75bfde.
constexpr SDL_Color kText = {222, 191, 117, 255};
// Its rects, from the constructor (0x484780).
constexpr SDL_Rect kDialog = {(1024 - 389) / 2, (768 - 165) / 2, 389, 165};
constexpr SDL_Rect kTitle = {kDialog.x + 56, kDialog.y + 12, 277, 21};
constexpr SDL_Rect kBody = {kDialog.x + 46, kDialog.y + 51, 304, 73};
constexpr SDL_Rect kOkay = {kDialog.x + 91, kDialog.y + 132, 81, 23};
constexpr SDL_Rect kCancel = {kDialog.x + 219, kDialog.y + 132, 81, 23};
}  // namespace

ConfirmDialog::ConfirmDialog(SDL_Renderer* renderer, const data::DataRegistry& registry) {
    const auto art = registry.game_data_dir() / "sprites" / "ui" / "a_ui";
    back_ = render::Texture::load(renderer, art / "cdlg" / "back.png");
    button_ = render::Texture::load(renderer, art / "stdc" / "wbut.png");
    okay_label_ = registry.text("uist.misc.okay", "Okay");
    cancel_label_ = registry.text("uist.misc.canc", "Cancel");
}

void ConfirmDialog::open(std::string title, std::string body) {
    title_ = std::move(title);
    body_ = std::move(body);
    open_ = true;
    pressed_ = Choice::None;
}

void ConfirmDialog::close() {
    open_ = false;
    pressed_ = Choice::None;
}

ConfirmDialog::Choice ConfirmDialog::hit(int mx, int my) {
    const SDL_Point p{mx, my};
    if (SDL_PointInRect(&p, &kOkay)) return Choice::Okay;
    if (SDL_PointInRect(&p, &kCancel)) return Choice::Cancel;
    return Choice::None;
}

ConfirmDialog::Choice ConfirmDialog::handle_event(const SDL_Event& event) {
    if (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_ESCAPE &&
        !event.key.repeat) {
        close();
        return Choice::Cancel;
    }
    if (event.type == SDL_MOUSEBUTTONDOWN && event.button.button == SDL_BUTTON_LEFT) {
        pressed_ = hit(event.button.x, event.button.y);
    } else if (event.type == SDL_MOUSEBUTTONUP && event.button.button == SDL_BUTTON_LEFT) {
        const Choice choice = hit(event.button.x, event.button.y);
        const bool clicked = choice != Choice::None && choice == pressed_;
        pressed_ = Choice::None;
        if (clicked) {
            close();
            return choice;
        }
    }
    return Choice::None;
}

void ConfirmDialog::render(SDL_Renderer* renderer, render::FontCache& fonts) const {
    if (!open_) return;
    if (back_.valid()) SDL_RenderCopy(renderer, back_.handle(), nullptr, &kDialog);

    render::BitmapFont* font = fonts.get("seri", 11);
    const int cell = font ? font->ascender() + font->descender() + 1 : 0;
    const auto line = [&](const std::string& text, int y, const SDL_Rect& box, int press) {
        const int x = box.x + (box.w - font->measure_text(text.c_str())) / 2;
        font->draw_text_shadowed(renderer, text.c_str(), x, y + font->ascender() + press,
                                 kText, kShadow);
    };
    const auto button = [&](Choice choice, const SDL_Rect& box, const std::string& label) {
        const bool down = pressed_ == choice;
        // The art holds the normal and pressed frames side by side.
        const SDL_Rect src{down ? box.w : 0, 0, box.w, box.h};
        if (button_.valid()) SDL_RenderCopy(renderer, button_.handle(), &src, &box);
        if (font) line(label, box.y + (box.h - cell) / 2, box, down ? 1 : 0);
    };
    button(Choice::Okay, kOkay, okay_label_);
    button(Choice::Cancel, kCancel, cancel_label_);
    if (!font) return;

    line(title_, kTitle.y + (kTitle.h - cell) / 2, kTitle, 0);

    std::vector<std::string> lines(1);
    std::istringstream words(body_);
    for (std::string word; words >> word;) {
        const std::string longer = lines.back().empty() ? word : lines.back() + " " + word;
        if (!lines.back().empty() && font->measure_text(longer.c_str()) > kBody.w)
            lines.push_back(word);
        else
            lines.back() = longer;
    }
    int y = kBody.y + (kBody.h - cell * static_cast<int>(lines.size())) / 2;
    for (const std::string& text : lines) {
        line(text, y, kBody, 0);
        y += cell;
    }
}

}  // namespace opente::ui
