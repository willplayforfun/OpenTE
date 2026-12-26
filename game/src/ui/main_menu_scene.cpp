#include "ui/main_menu_scene.h"

#include <sstream>
#include <string>
#include <vector>

#include "render/font.h"

namespace opente::ui {

// Normal text: 0x002fbdfc COLORREF (BBGGRR) → R=0xfc G=0xbd B=0x2f (golden amber).
static constexpr SDL_Color kGold   = {252, 189,  47, 255};
// Hover/pressed text: plain white.
static constexpr SDL_Color kWhite  = {255, 255, 255, 255};
// Greyed-out for disabled buttons.
static constexpr SDL_Color kDim    = {100,  75,  19, 160};
// Drop shadow behind all button text.
static constexpr SDL_Color kShadow = {  0,   0,   0, 255};
// Confirmation dialog text: COLORREF 0x75bfde.
static constexpr SDL_Color kDialogText = {222, 191, 117, 255};

// Its rects, from the constructor (0x484780), centred on the 1024x768 canvas.
static constexpr SDL_Rect kDialog = {(1024 - 389) / 2, (768 - 165) / 2, 389, 165};
static constexpr SDL_Rect kDialogTitle = {kDialog.x + 56, kDialog.y + 12, 277, 21};
static constexpr SDL_Rect kDialogBody = {kDialog.x + 46, kDialog.y + 51, 304, 73};
static constexpr SDL_Rect kOkay = {kDialog.x + 91, kDialog.y + 132, 81, 23};
static constexpr SDL_Rect kCancel = {kDialog.x + 219, kDialog.y + 132, 81, 23};

// See documentation/main-menu-re.md "Widget rectangles".
const MainMenuScene::Button MainMenuScene::kButtons[] = {
    // id      rect                    label           pt  enabled
    {"game", {655, 135, 354, 30}, "New Game",    24, true },
    {"load", {655, 184, 354, 30}, "Load Game",   24, true },
    {"tuto", {655, 239, 354, 30}, "Tutorial",    24, true },
    {"quit", {655, 293, 354, 30}, "Quit",        24, true },
    {"save", {655, 344, 354, 30}, "Save Game",   24, false},  // no active game
    {"resu", {655, 395, 354, 30}, "Resume",      24, false},  // no active game
    {"cred", {655, 592, 200, 25}, "Credits",     14, true },
    {"high", {655, 628, 200, 25}, "High Scores", 14, true },
    {"opts", {655, 664, 200, 25}, "Options",     14, true },
};
const int MainMenuScene::kButtonCount =
    static_cast<int>(sizeof(kButtons) / sizeof(kButtons[0]));

MainMenuScene::MainMenuScene(SDL_Window* window,
                              SDL_Renderer* renderer,
                              const data::DataRegistry& registry)
    : window_(window),
      renderer_(renderer)
{
    SDL_RenderSetLogicalSize(renderer_, kLogicalW, kLogicalH);

    const auto ui_dir    = registry.game_data_dir() / "sprites" / "ui" / "main";
    const auto fonts_dir = registry.game_data_dir() / "fonts";

    lbak_ = render::Texture::load(renderer_, ui_dir / "lbak.png");

    fonts_.init(renderer_, fonts_dir);

    const auto art_dir = registry.game_data_dir() / "sprites" / "ui" / "a_ui";
    confirm_back_ = render::Texture::load(renderer_, art_dir / "cdlg" / "back.png");
    confirm_button_ = render::Texture::load(renderer_, art_dir / "stdc" / "wbut.png");
    confirm_title_ = registry.text("uist.misc.quti", "Quit Game Confirmation");
    confirm_text_ = registry.text("uist.misc.qume",
                                  "The current game will be lost. Are you sure you wish to quit?");
    okay_label_ = registry.text("uist.misc.okay", "Okay");
    cancel_label_ = registry.text("uist.misc.canc", "Cancel");
}

MainMenuScene::~MainMenuScene() {
    // Remove logical scaling so the next scene sees the real window size.
    SDL_RenderSetLogicalSize(renderer_, 0, 0);
}

bool MainMenuScene::handle_event(const SDL_Event& event) {
    if (confirming_) {
        handle_confirm_event(event);
        return false;
    }
    switch (event.type) {
    case SDL_MOUSEMOTION:
        hovered_ = hit_button(event.motion.x, event.motion.y);
        break;

    case SDL_MOUSEBUTTONDOWN:
        if (event.button.button == SDL_BUTTON_LEFT) {
            int idx = hit_button(event.button.x, event.button.y);
            if (idx >= 0 && kButtons[idx].enabled)
                pressed_ = idx;
        }
        break;

    case SDL_MOUSEBUTTONUP:
        if (event.button.button == SDL_BUTTON_LEFT) {
            int idx = hit_button(event.button.x, event.button.y);
            if (pressed_ >= 0 && pressed_ == idx && kButtons[idx].enabled)
                activate(idx);
            pressed_ = -1;
        }
        break;

    case SDL_KEYDOWN:
        if (event.key.keysym.sym == SDLK_ESCAPE && !event.key.repeat) {
            confirming_ = true;
            hovered_ = pressed_ = -1;
        }
        break;

    default:
        break;
    }
    return false;
}

void MainMenuScene::update(float /*dt*/) {}

void MainMenuScene::render() {
    SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 255);
    SDL_RenderClear(renderer_);
    render_background();
    render_buttons();
    if (confirming_) render_confirm();
}

void MainMenuScene::render_background() {
    if (!lbak_.valid()) return;
    SDL_RenderCopy(renderer_, lbak_.handle(), nullptr, nullptr);
}

void MainMenuScene::render_buttons() {
    for (int i = 0; i < kButtonCount; ++i) {
        const Button& btn = kButtons[i];
        const bool is_hovered = (hovered_ == i) && btn.enabled;
        const bool is_pressed = (pressed_ == i) && btn.enabled;

        render::BitmapFont* font = fonts_.get("seri", btn.font_pt);
        if (!font) continue;

        // Disabled → dim gold; hover/press → white; normal → gold.
        SDL_Color color;
        if (!btn.enabled)   color = kDim;
        else if (is_hovered || is_pressed) color = kWhite;
        else                color = kGold;

        const int text_w = font->measure_text(btn.label);
        int text_x    = btn.rect.x + (btn.rect.w - text_w) / 2;
        int baseline_y = btn.rect.y +
            (btn.rect.h + font->ascender() - font->descender()) / 2;

        // On press: shift +1 right +1 down
        if (is_pressed) {
            text_x     += 1;
            baseline_y += 1;
        }

        font->draw_text_shadowed(renderer_, btn.label,
                                  text_x, baseline_y, color, kShadow);
    }
}

MainMenuScene::Choice MainMenuScene::confirm_hit(int mx, int my) {
    const SDL_Point p{mx, my};
    if (SDL_PointInRect(&p, &kOkay)) return Choice::Okay;
    if (SDL_PointInRect(&p, &kCancel)) return Choice::Cancel;
    return Choice::None;
}

void MainMenuScene::handle_confirm_event(const SDL_Event& event) {
    if (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_ESCAPE &&
        !event.key.repeat) {
        confirming_ = false;
        confirm_pressed_ = Choice::None;
    } else if (event.type == SDL_MOUSEBUTTONDOWN && event.button.button == SDL_BUTTON_LEFT) {
        confirm_pressed_ = confirm_hit(event.button.x, event.button.y);
    } else if (event.type == SDL_MOUSEBUTTONUP && event.button.button == SDL_BUTTON_LEFT) {
        const Choice choice = confirm_hit(event.button.x, event.button.y);
        if (choice != Choice::None && choice == confirm_pressed_) {
            if (choice == Choice::Okay) wants_quit_ = true;
            confirming_ = false;
        }
        confirm_pressed_ = Choice::None;
    }
}

void MainMenuScene::render_confirm() {
    if (confirm_back_.valid())
        SDL_RenderCopy(renderer_, confirm_back_.handle(), nullptr, &kDialog);

    render::BitmapFont* font = fonts_.get("seri", 11);
    const int cell = font ? font->ascender() + font->descender() + 1 : 0;
    const auto line = [&](const std::string& text, int y, const SDL_Rect& box, int press) {
        const int x = box.x + (box.w - font->measure_text(text.c_str())) / 2;
        font->draw_text_shadowed(renderer_, text.c_str(), x, y + font->ascender() + press,
                                 kDialogText, kShadow);
    };
    const auto button = [&](Choice choice, const SDL_Rect& box, const std::string& label) {
        const bool down = confirm_pressed_ == choice;
        // The art holds the normal and pressed frames side by side.
        const SDL_Rect src{down ? box.w : 0, 0, box.w, box.h};
        if (confirm_button_.valid())
            SDL_RenderCopy(renderer_, confirm_button_.handle(), &src, &box);
        if (font) line(label, box.y + (box.h - cell) / 2, box, down ? 1 : 0);
    };
    button(Choice::Okay, kOkay, okay_label_);
    button(Choice::Cancel, kCancel, cancel_label_);
    if (!font) return;

    line(confirm_title_, kDialogTitle.y + (kDialogTitle.h - cell) / 2, kDialogTitle, 0);

    std::vector<std::string> lines(1);
    std::istringstream words(confirm_text_);
    for (std::string word; words >> word;) {
        const std::string longer = lines.back().empty() ? word : lines.back() + " " + word;
        if (!lines.back().empty() && font->measure_text(longer.c_str()) > kDialogBody.w)
            lines.push_back(word);
        else
            lines.back() = longer;
    }
    int y = kDialogBody.y + (kDialogBody.h - cell * static_cast<int>(lines.size())) / 2;
    for (const std::string& text : lines) {
        line(text, y, kDialogBody, 0);
        y += cell;
    }
}

int MainMenuScene::hit_button(int mx, int my) const {
    for (int i = 0; i < kButtonCount; ++i) {
        const SDL_Rect& r = kButtons[i].rect;
        if (mx >= r.x && mx < r.x + r.w && my >= r.y && my < r.y + r.h)
            return i;
    }
    return -1;
}

void MainMenuScene::activate(int idx) {
    const char* id = kButtons[idx].id;
    if (std::string(id) == "quit") {
        confirming_ = true;
        hovered_ = -1;
    }
    else if (std::string(id) == "game")
        wants_start_game_ = true;
    // load, tuto, high, opts, cred: not yet implemented.
}

}  // namespace opente::ui
