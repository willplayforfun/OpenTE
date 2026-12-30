#include "ui/high_score_scene.h"

#include <algorithm>

#include "render/font.h"
#include "ui/number_format.h"
#include "ui/palette.h"
#include "ui/rank_title.h"
#include "ui/scaling.h"
#include "ui/sprite_draw.h"
#include "ui/text_layout.h"

namespace opente::ui {

namespace {

constexpr Rect kList = {640, 100, 369, 528};
constexpr int kRowH = 66;
constexpr int kRows = kList.h / kRowH;
constexpr Rect kUp = {785, 60, 78, 27};
constexpr Rect kDown = {786, 641, 76, 26};

constexpr Rect kMainMenu = {640, 679, 369, 25};
// At game over, with Continue Game beside it.
constexpr Rect kMainMenuHalf = {639, 679, 182, 25};
constexpr Rect kContinue = {827, 679, 182, 25};

// The framed panel on the left, and what is in it.
constexpr Rect kFrame = {39, 88, 542, 575};
constexpr Rect kTitle = shifted({16, 32, 505, 41}, kFrame.x, kFrame.y);
constexpr Rect kScores = shifted({16, 99, 506, 430}, kFrame.x, kFrame.y);
constexpr int kScoreH = 50;
constexpr Rect kGameOver = shifted({13, 375, 512, 175}, kFrame.x, kFrame.y);
// Within the Game Over panel.
constexpr Rect kGameOverTitle = {3, 0, 505, 36};
constexpr Rect kWithScore = {4, 38, 503, 20};
constexpr Rect kCareer = {4, 58, 503, 24};
constexpr Rect kNameBox = {8, 88, 497, 83};
// Within the name box.
constexpr Rect kHighScore = {4, 7, 488, 21};
constexpr Rect kEnterName = {4, 30, 488, 19};
constexpr Rect kNameField = {5, 55, 487, 26};

// A name must fit its field and its row of the table.
constexpr int kNameRowW = 353;
constexpr int kMaxNameLength = 40;

enum Align { kLeft, kCentre, kRight };

/// One line of text against the left, middle or right of `box`, shadowed 2px.
void line(SDL_Renderer* renderer, render::BitmapFont* font, const std::string& text,
          const Rect& box, SDL_Color color, int align) {
    if (!font) return;
    Rect at = box;
    if (align == kRight) {
        at.w = font->measure_text(text.c_str());
        at.x = box.x + box.w - at.w - 2;
    }
    draw_line(renderer, font, text, at, color, align == kCentre, 2);
}

}  // namespace

HighScoreScene::HighScoreScene(SDL_Renderer* renderer, const data::DataRegistry& registry,
                               audio::AudioSystem& audio, const input::KeyBindings& keys,
                               core::HighScoreService& scores, std::optional<Result> result)
    : renderer_(renderer),
      registry_(&registry),
      audio_(&audio),
      keys_(&keys),
      scores_(&scores),
      sprites_(renderer, registry),
      result_(std::move(result)) {
    SDL_RenderSetLogicalSize(renderer_, kBaseW, kBaseH);
    fonts_.init(renderer_, registry.game_data_dir() / "fonts");

    episodes_ = scores_->episodes();
    if (result_ && std::find(episodes_.begin(), episodes_.end(), result_->episode_id) ==
                       episodes_.end())
        episodes_.push_back(result_->episode_id);
    std::erase_if(episodes_, [&](const std::string& id) {
        return registry_->episodes().count(id) == 0;
    });
    std::stable_sort(episodes_.begin(), episodes_.end(),
                     [&](const std::string& a, const std::string& b) {
                         return registry_->episodes().at(a).list_order <
                                registry_->episodes().at(b).list_order;
                     });

    if (!result_) return;
    const auto found = std::find(episodes_.begin(), episodes_.end(), result_->episode_id);
    if (found != episodes_.end()) {
        selected_ = static_cast<int>(found - episodes_.begin());
        first_row_ = std::clamp(selected_ - kRows / 2, 0, last_first_row());
    }
    place_ = scores_->place(result_->episode_id, result_->score);
    if (const std::optional<std::string> known = scores_->player_name())
        name_ = *known;
    else
        asks_name_ = place_.has_value();
    if (naming()) SDL_StartTextInput();
}

HighScoreScene::~HighScoreScene() {
    if (naming()) SDL_StopTextInput();
    SDL_RenderSetLogicalSize(renderer_, 0, 0);
}

int HighScoreScene::last_first_row() const {
    return std::max(static_cast<int>(episodes_.size()) - kRows, 0);
}

HighScoreScene::Hit HighScoreScene::hit(int x, int y) const {
    if (first_row_ > 0 && kUp.contains(x, y)) return {Part::Up};
    if (first_row_ < last_first_row() && kDown.contains(x, y)) return {Part::Down};
    if (!result_) {
        if (kMainMenu.contains(x, y)) return {Part::MainMenu};
    } else {
        if (kMainMenuHalf.contains(x, y)) return {Part::MainMenu};
        if (kContinue.contains(x, y)) return {Part::Continue};
    }
    if (kList.contains(x, y)) {
        const int row = first_row_ + (y - kList.y) / kRowH;
        if (row < static_cast<int>(episodes_.size())) return {Part::Row, row};
    }
    return {};
}

void HighScoreScene::leave(bool to_game) {
    if (result_ && place_)
        scores_->submit(result_->episode_id, {result_->score, name_, result_->family});
    place_.reset();
    if (to_game)
        wants_continue_ = true;
    else
        wants_main_menu_ = true;
}

void HighScoreScene::activate(const Hit& target) {
    switch (target.part) {
    case Part::Row: selected_ = target.index; break;
    case Part::Up: --first_row_; break;
    case Part::Down: ++first_row_; break;
    case Part::MainMenu:
        audio_->play(audio::Cue::MenuClick);
        leave(false);
        break;
    case Part::Continue:
        audio_->play(audio::Cue::MenuClick);
        leave(true);
        break;
    case Part::None: break;
    }
}

void HighScoreScene::type(const SDL_Event& event) {
    if (event.type == SDL_TEXTINPUT) {
        // The game's fonts are ASCII.
        const unsigned char c = static_cast<unsigned char>(event.text.text[0]);
        const std::string longer = name_ + static_cast<char>(c);
        render::BitmapFont* field = fonts_.get("seri", 14);
        render::BitmapFont* row = fonts_.get("seri", 18);
        if (c < 32 || c > 126 || static_cast<int>(longer.size()) > kMaxNameLength ||
            (field && field->measure_text(longer.c_str()) > kNameField.w - 24) ||
            (row && row->measure_text(longer.c_str()) > kNameRowW)) {
            audio_->play(audio::Cue::KeyRefused);
            return;
        }
        name_ = longer;
        audio_->play(audio::Cue::KeyTyped);
    } else if (event.key.keysym.sym == SDLK_BACKSPACE && !name_.empty()) {
        // A name from a service may hold longer characters than one byte.
        while (name_.size() > 1 && (static_cast<unsigned char>(name_.back()) & 0xC0) == 0x80)
            name_.pop_back();
        name_.pop_back();
        audio_->play(audio::Cue::KeyErased);
    }
}

bool HighScoreScene::handle_event(const SDL_Event& event) {
    switch (event.type) {
    case SDL_KEYDOWN:
        // The name field takes its keys before the game's bindings see them.
        if (naming() && event.key.keysym.sym == SDLK_BACKSPACE)
            type(event);
        else if (keys_->action(event.key) == input::Action::Back && !event.key.repeat)
            leave(false);
        break;
    case SDL_TEXTINPUT:
        if (naming()) type(event);
        break;
    case SDL_MOUSEMOTION:
        hovered_ = hit(event.motion.x, event.motion.y);
        break;
    case SDL_MOUSEBUTTONDOWN:
        if (event.button.button == SDL_BUTTON_LEFT) {
            pressed_ = hit(event.button.x, event.button.y);
            if (pressed_.part != Part::None) audio_->button_down();
            if (pressed_.part == Part::Up || pressed_.part == Part::Down) {
                activate(pressed_);  // the list's arrows act at once
                repeat_.start();
            }
        }
        break;
    case SDL_MOUSEBUTTONUP:
        if (event.button.button == SDL_BUTTON_LEFT) {
            const Hit target = hit(event.button.x, event.button.y);
            const bool arrow = pressed_.part == Part::Up || pressed_.part == Part::Down;
            if (target == pressed_ && target.part != Part::None) {
                audio_->button_up();
                if (!arrow) activate(target);
            }
            pressed_ = {};
            hovered_ = hit(event.button.x, event.button.y);
        }
        break;
    default:
        break;
    }
    return false;
}

void HighScoreScene::update(float dt) {
    scores_->poll();
    const bool arrow = pressed_.part == Part::Up || pressed_.part == Part::Down;
    // `hovered_` is as of the last movement, so the ends of the list are checked too.
    const bool at_end = pressed_.part == Part::Up ? first_row_ <= 0
                                                  : first_row_ >= last_first_row();
    if (!arrow || !(hovered_ == pressed_) || at_end || !repeat_.due(dt)) return;
    audio_->button_down();
    activate(pressed_);
}

void HighScoreScene::render() {
    SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 255);
    SDL_RenderClear(renderer_);

    const std::string art =
        episodes_.empty()
            ? std::string("ep01")
            : registry_->episodes().at(episodes_[static_cast<std::size_t>(selected_)]).map_art;
    blit(renderer_, sprites_, "ui.a_ui.wmap." + art + ".dark", 0, 0);
    dim(renderer_, kFrame);
    blit(renderer_, sprites_, "ui.a_ui.wmap.fram", kFrame.x, kFrame.y);

    line(renderer_, fonts_.get("seri", 24), registry_->text("high.labl.titl", "High Scores:"),
         kTitle, kMenuGold, kCentre);
    render_scores();
    if (result_) render_game_over();
    render_episodes();

    if (!result_) {
        render_button(registry_->text("high.labl.exit", "Main Menu"), kMainMenu, kCentre,
                      Part::MainMenu);
    } else {
        render_button(registry_->text("high.labl.exit", "Main Menu"), kMainMenuHalf, kCentre,
                      Part::MainMenu);
        render_button(registry_->text("high.labl.resu", "Continue Game"), kContinue, kCentre,
                      Part::Continue);
    }
}

void HighScoreScene::render_row(int y, int number, const core::HighScore& entry,
                                const data::Episode& episode) {
    const auto at = [&](int x, int dy, int w, int h) {
        return Rect{kScores.x + x, y + dy, w, h};
    };
    line(renderer_, fonts_.get("seri", 24), std::to_string(number) + ".", at(3, 9, 50, 32),
         kMenuGold, kCentre);
    line(renderer_, fonts_.get("seri", 18), entry.name, at(56, 0, kNameRowW, 33), kMenuGold,
         kLeft);
    const int family = entry.family - 1;
    if (family >= 0 && family < static_cast<int>(episode.players.size()))
        line(renderer_, fonts_.get("seri", 9),
             episode.players[static_cast<std::size_t>(family)].family, at(56, 32, 177, 18),
             kMenuGold, kLeft);
    line(renderer_, fonts_.get("clea", 14), format_number(entry.score), at(408, 0, 97, 30),
         kMenuGold, kRight);
    line(renderer_, fonts_.get("seri", 11), rank_title(*registry_, episode, entry.score),
         at(232, 30, 273, 20), kMenuGold, kRight);
}

void HighScoreScene::render_scores() {
    if (episodes_.empty()) return;
    const std::string& id = episodes_[static_cast<std::size_t>(selected_)];
    const data::Episode& episode = registry_->episodes().at(id);
    std::vector<core::HighScore> entries = scores_->top(id);
    // The new score stands in its place while its name is typed.
    if (result_ && place_ && result_->episode_id == id && *place_ <= entries.size()) {
        entries.insert(entries.begin() + static_cast<std::ptrdiff_t>(*place_),
                       {result_->score, name_, result_->family});
        if (entries.size() > core::HighScoreService::kPlaces)
            entries.resize(core::HighScoreService::kPlaces);
    }
    for (std::size_t i = 0; i < entries.size(); ++i)
        render_row(kScores.y + static_cast<int>(i) * kScoreH, static_cast<int>(i) + 1,
                   entries[i], episode);
}

void HighScoreScene::render_game_over() {
    const data::Episode& episode = registry_->episode(result_->episode_id);
    // Without a name to ask for, what is left sits in the middle of the space.
    const bool asking = asks_name_;
    const int top = kGameOver.y + (asking ? 0 : kNameBox.h / 2);
    const auto at = [&](const Rect& r) { return shifted(r, kGameOver.x, top); };

    line(renderer_, fonts_.get("seri", 18), registry_->text("high.labl.gola", "Game Over"),
         at(kGameOverTitle), kWhite, kCentre);
    const std::string score = fill_placeholders(
        registry_->text("high.labl.got1", "With a score of [1:score], you begin a career as a:"),
        {format_number(result_->score)});
    line(renderer_, fonts_.get("seri", 10), score, at(kWithScore), kMenuGold, kCentre);
    line(renderer_, fonts_.get("seri", 11), rank_title(*registry_, episode, result_->score),
         at(kCareer), kMenuGold, kCentre);
    if (!asking) return;

    const auto in_box = [&](const Rect& r) {
        return at(shifted(r, kNameBox.x, kNameBox.y));
    };
    line(renderer_, fonts_.get("seri", 12), registry_->text("high.labl.hst1", "High Score!"),
         in_box(kHighScore), kWhite, kCentre);
    line(renderer_, fonts_.get("seri", 10),
         registry_->text("high.labl.hst2", "Please enter your name for the records:"),
         in_box(kEnterName), kMenuGold, kCentre);
    const Rect field = in_box(kNameField);
    const SDL_Rect edge = field.to_sdl();
    SDL_SetRenderDrawColor(renderer_, kMenuGold.r, kMenuGold.g, kMenuGold.b, 255);
    SDL_RenderDrawRect(renderer_, &edge);
    line(renderer_, fonts_.get("seri", 14), name_ + "|",
         {field.x + 8, field.y, field.w - 16, field.h}, kMenuGold, kLeft);
}

void HighScoreScene::render_episodes() {
    const int count = static_cast<int>(episodes_.size());
    for (int i = first_row_; i < std::min(first_row_ + kRows, count); ++i) {
        const data::Episode& episode =
            registry_->episodes().at(episodes_[static_cast<std::size_t>(i)]);
        const int y = kList.y + (i - first_row_) * kRowH;
        if (i == selected_) {
            const SDL_Rect row{kList.x, y, kList.w, kRowH};
            SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 255);
            SDL_RenderFillRect(renderer_, &row);
            SDL_SetRenderDrawColor(renderer_, kMenuGold.r, kMenuGold.g, kMenuGold.b, 255);
            for (int inset = 0; inset < 2; ++inset) {
                const SDL_Rect outline{row.x + inset, row.y + inset, row.w - 2 * inset,
                                       row.h - 2 * inset};
                SDL_RenderDrawRect(renderer_, &outline);
            }
        }
        line(renderer_, fonts_.get("seri", 14), episode.name, {kList.x + 8, y + 9, 337, 20},
             kMenuGold, kCentre);
        line(renderer_, fonts_.get("sans", 10), episode.desc, {kList.x + 8, y + 30, 337, 20},
             kMenuGold, kCentre);
    }

    if (first_row_ > 0)
        blit_frame(renderer_, sprites_, "ui.a_ui.main.stup", pressed_.part == Part::Up, kUp);
    if (first_row_ < last_first_row())
        blit_frame(renderer_, sprites_, "ui.a_ui.main.stdn", pressed_.part == Part::Down, kDown);
}

void HighScoreScene::render_button(const std::string& label, const Rect& box, int align,
                                   Part part) {
    render::BitmapFont* font = fonts_.get("seri", 14);
    if (!font) return;
    Rect at = box;
    if (pressed_.part == part) {
        ++at.x;
        ++at.y;
    }
    const bool lit = hovered_.part == part || pressed_.part == part;
    line(renderer_, font, label, at, lit ? kWhite : kMenuGold, align);
}

}  // namespace opente::ui
