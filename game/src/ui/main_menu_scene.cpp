#include "ui/main_menu_scene.h"

#include <string>

#include "render/font.h"
#include "ui/palette.h"
#include "ui/scaling.h"

namespace opente::ui {

// Drop shadow behind all button text.
static constexpr SDL_Color kShadow = {  0,   0,   0, 255};
const MainMenuScene::Button MainMenuScene::kButtons[] = {
    // id      rect                    label           pt  enabled
    {"game", {655, 135, 354, 30}, "New Game",    24, true },
    {"load", {655, 184, 354, 30}, "Load Game",   24, true },
    {"tuto", {655, 239, 354, 30}, "Learn to Play", 24, false},  // no tutorial yet
    {"quit", {655, 293, 354, 30}, "Quit",        24, true },
    {"save", {655, 344, 354, 30}, "Save Game",   24, false},  // needs a game
    {"resu", {655, 395, 354, 30}, "Resume",      24, false},  // needs a game
    {"cred", {655, 592, 200, 25}, "Credits",     14, true },
    {"high", {655, 628, 200, 25}, "High Scores", 14, true },
    {"opts", {655, 664, 200, 25}, "Options",     14, true },
};
const int MainMenuScene::kButtonCount =
    static_cast<int>(sizeof(kButtons) / sizeof(kButtons[0]));

MainMenuScene::MainMenuScene(SDL_Renderer* renderer,
                              const data::DataRegistry& registry,
                              audio::AudioSystem& audio,
                              input::KeyBindings& keys,
                              core::UserSettings& settings,
                              std::function<void()> on_settings_changed,
                              bool game_active)
    : renderer_(renderer),
      registry_(&registry),
      confirm_(renderer, registry, audio, keys),
      audio_(&audio),
      keys_(&keys),
      game_active_(game_active),
      options_(renderer, registry, audio, keys, settings, fonts_,
               std::move(on_settings_changed))
{
    SDL_RenderSetLogicalSize(renderer_, kBaseW, kBaseH);

    const auto ui_dir    = registry.game_data_dir() / "sprites" / "ui" / "main";
    const auto fonts_dir = registry.game_data_dir() / "fonts";

    lbak_ = render::Texture::load(renderer_, ui_dir / "lbak.png");
    dark_ = render::Texture::load(
        renderer_, registry.game_data_dir() / "sprites" / "ui" / "a_ui" / "main" / "dark.png");

    fonts_.init(renderer_, fonts_dir);
}

MainMenuScene::~MainMenuScene() {
    // Remove logical scaling so the next scene sees the real window size.
    SDL_RenderSetLogicalSize(renderer_, 0, 0);
}

bool MainMenuScene::handle_event(const SDL_Event& event) {
    if (confirm_.is_open()) {
        if (confirm_.handle_event(event) == ConfirmDialog::Choice::Okay) {
            if (pending_ == Pending::Quit) wants_quit_ = true;
            else if (pending_ == Pending::LoadGame) wants_load_ = true;
            else wants_new_game_ = true;
        }
        return false;
    }
    if (options_.is_open()) {
        options_.handle_event(event);
        hovered_ = pressed_ = -1;
        return false;
    }
    switch (event.type) {
    case SDL_MOUSEMOTION:
        hovered_ = hit_button(event.motion.x, event.motion.y);
        break;

    case SDL_MOUSEBUTTONDOWN:
        if (event.button.button == SDL_BUTTON_LEFT) {
            int idx = hit_button(event.button.x, event.button.y);
            if (idx >= 0 && enabled(idx)) {
                pressed_ = idx;
                audio_->button_down();
            }
        }
        break;

    case SDL_MOUSEBUTTONUP:
        if (event.button.button == SDL_BUTTON_LEFT) {
            int idx = hit_button(event.button.x, event.button.y);
            if (pressed_ >= 0 && pressed_ == idx && enabled(idx)) {
                audio_->button_up();
                activate(idx);
            }
            pressed_ = -1;
        }
        break;

    case SDL_KEYDOWN:
        if (keys_->action(event.key) == input::Action::Back && !event.key.repeat) {
            confirm_quit();
        }
        break;

    default:
        break;
    }
    return false;
}

void MainMenuScene::update(float dt) {
    if (options_.is_open()) options_.update(dt);
}

void MainMenuScene::render() {
    SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 255);
    SDL_RenderClear(renderer_);
    render_background();
    if (options_.is_open())
        options_.render();
    else
        render_buttons();
    confirm_.render(renderer_, fonts_);
}

void MainMenuScene::render_background() {
    const render::Texture& back = options_.is_open() && dark_.valid() ? dark_ : lbak_;
    if (!back.valid()) return;
    SDL_RenderCopy(renderer_, back.handle(), nullptr, nullptr);
}

void MainMenuScene::render_buttons() {
    for (int i = 0; i < kButtonCount; ++i) {
        // Unavailable buttons are not shown; the others keep their places.
        if (!enabled(i)) continue;
        const Button& btn = kButtons[i];
        const bool is_hovered = hovered_ == i;
        const bool is_pressed = pressed_ == i;

        render::BitmapFont* font = fonts_.get("seri", btn.font_pt);
        if (!font) continue;

        // Hover/press → white; normal → gold.
        const SDL_Color color = is_hovered || is_pressed ? kWhite : kMenuGold;

        // Labels are left-aligned, so large and small buttons share one edge.
        int text_x    = btn.rect.x;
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

int MainMenuScene::hit_button(int mx, int my) const {
    for (int i = 0; i < kButtonCount; ++i) {
        const SDL_Rect& r = kButtons[i].rect;
        if (mx >= r.x && mx < r.x + r.w && my >= r.y && my < r.y + r.h)
            return i;
    }
    return -1;
}

bool MainMenuScene::enabled(int idx) const {
    const std::string id = kButtons[idx].id;
    if (id == "resu" || id == "save") return game_active_;
    return kButtons[idx].enabled;
}

void MainMenuScene::confirm_quit() {
    pending_ = Pending::Quit;
    confirm_.open(registry_->text("uist.misc.quti", "Quit Game Confirmation"),
                  registry_->text("uist.misc.qume",
                                  "The current game will be lost. Are you sure you wish to quit?"));
    hovered_ = pressed_ = -1;
}

void MainMenuScene::activate(int idx) {
    const std::string id = kButtons[idx].id;
    audio_->play(audio::Cue::MenuClick);
    if (id == "quit") {
        confirm_quit();
    } else if (id == "resu") {
        wants_resume_ = true;
    } else if (id == "save") {
        wants_save_ = true;
    } else if (id == "high") {
        wants_high_scores_ = true;
    } else if (id == "opts") {
        options_.open();
        hovered_ = -1;
    } else if (id == "game") {
        if (!game_active_) {
            wants_new_game_ = true;
            return;
        }
        pending_ = Pending::NewGame;
        confirm_abandon();
    } else if (id == "load") {
        if (!game_active_) {
            wants_load_ = true;
            return;
        }
        pending_ = Pending::LoadGame;
        confirm_abandon();
    }
    // tuto, cred: not yet implemented.
}

void MainMenuScene::confirm_abandon() {
    confirm_.open(registry_->text("uist.misc.diti", "Abandon Game Confirmation"),
                  registry_->text("uist.misc.dime",
                                  "The current game will be lost. Do you wish to continue?"));
    hovered_ = -1;
}

}  // namespace opente::ui
