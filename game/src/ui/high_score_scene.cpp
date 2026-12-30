#include "ui/high_score_scene.h"

#include <algorithm>

#include "render/font.h"
#include "ui/episode_list.h"
#include "ui/number_format.h"
#include "ui/palette.h"
#include "ui/rank_title.h"
#include "ui/scaling.h"
#include "ui/sprite_draw.h"
#include "ui/text_layout.h"

namespace opente::ui {

namespace {

constexpr Rect kUp = {785, 60, 78, 27};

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
      result_(std::move(result)),
      list_(episode_list(kUp)) {
    SDL_RenderSetLogicalSize(renderer_, kBaseW, kBaseH);
    fonts_.init(renderer_, registry.game_data_dir() / "fonts");

    episodes_ = scores_->episodes();
    if (result_ && std::find(episodes_.begin(), episodes_.end(), result_->episode_id) ==
                       episodes_.end())
        episodes_.push_back(result_->episode_id);
    std::erase_if(episodes_, [&](const std::string& id) {
        return registry_->episodes().count(id) == 0;
    });
    sort_by_list_order(registry, episodes_);
    list_.set_count(static_cast<int>(episodes_.size()));
    if (!episodes_.empty()) list_.select(0);

    if (!result_) return;
    const auto found = std::find(episodes_.begin(), episodes_.end(), result_->episode_id);
    if (found != episodes_.end()) {
        list_.select(static_cast<int>(found - episodes_.begin()));
        list_.reveal(list_.selected());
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

std::string HighScoreScene::selected_id() const {
    if (list_.selected() < 0) return "";
    return episodes_[static_cast<std::size_t>(list_.selected())];
}

HighScoreScene::Hit HighScoreScene::hit(int x, int y) const {
    if (list_.on_up(x, y)) return {Part::Up};
    if (list_.on_down(x, y)) return {Part::Down};
    if (!result_) {
        if (kMainMenu.contains(x, y)) return {Part::MainMenu};
    } else {
        if (kMainMenuHalf.contains(x, y)) return {Part::MainMenu};
        if (kContinue.contains(x, y)) return {Part::Continue};
    }
    const int row = list_.row_at(x, y);
    if (row >= 0) return {Part::Row, row};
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
    case Part::Row: list_.select(target.index); break;
    case Part::Up: list_.scroll(-1); break;
    case Part::Down: list_.scroll(1); break;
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
    default:
        mouse_.handle_event(
            event, *audio_, [this](int x, int y) { return hit(x, y); },
            [this](const Hit& target, int) { activate(target); });
        break;
    }
    return false;
}

void HighScoreScene::update(float dt) {
    scores_->poll();
    mouse_.update(dt, *audio_, list_.can_scroll(mouse_.held(Part::Up) ? -1 : 1),
                  [this](const Hit& target, int) { activate(target); });
}

void HighScoreScene::render() {
    SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 255);
    SDL_RenderClear(renderer_);

    const std::string art = episodes_.empty()
                                ? std::string("ep01")
                                : registry_->episodes().at(selected_id()).map_art;
    blit(renderer_, sprites_, "ui.a_ui.wmap." + art + ".dark", 0, 0);
    dim(renderer_, kFrame);
    blit(renderer_, sprites_, "ui.a_ui.wmap.fram", kFrame.x, kFrame.y);

    draw_aligned_line(renderer_, fonts_.get("seri", 24),
                      registry_->text("high.labl.titl", "High Scores:"), kTitle, kMenuGold,
                      TextAlign::Centre);
    render_scores();
    if (result_) render_game_over();
    render_episodes();

    render_button(registry_->text("high.labl.exit", "Main Menu"),
                  result_ ? kMainMenuHalf : kMainMenu, Part::MainMenu);
    if (result_)
        render_button(registry_->text("high.labl.resu", "Continue Game"), kContinue,
                      Part::Continue);
}

void HighScoreScene::render_row(int y, int number, const core::HighScore& entry,
                                const data::Episode& episode) {
    const auto at = [&](int x, int dy, int w, int h) {
        return Rect{kScores.x + x, y + dy, w, h};
    };
    const auto line = [&](const char* face, int size, const std::string& text, const Rect& box,
                          TextAlign align) {
        draw_aligned_line(renderer_, fonts_.get(face, size), text, box, kMenuGold, align);
    };
    line("seri", 24, std::to_string(number) + ".", at(3, 9, 50, 32), TextAlign::Centre);
    line("seri", 18, entry.name, at(56, 0, kNameRowW, 33), TextAlign::Left);
    const int family = entry.family - 1;
    if (family >= 0 && family < static_cast<int>(episode.players.size()))
        line("seri", 9, episode.players[static_cast<std::size_t>(family)].family,
             at(56, 32, 177, 18), TextAlign::Left);
    line("clea", 14, format_number(entry.score), at(408, 0, 97, 30), TextAlign::Right);
    line("seri", 11, rank_title(*registry_, episode, entry.score), at(232, 30, 273, 20),
         TextAlign::Right);
}

void HighScoreScene::render_scores() {
    if (episodes_.empty()) return;
    const std::string id = selected_id();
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

    const auto line = [&](int size, const std::string& text, const Rect& box, SDL_Color color) {
        draw_aligned_line(renderer_, fonts_.get("seri", size), text, box, color,
                          TextAlign::Centre);
    };
    line(18, registry_->text("high.labl.gola", "Game Over"), at(kGameOverTitle), kWhite);
    const std::string score = fill_placeholders(
        registry_->text("high.labl.got1", "With a score of [1:score], you begin a career as a:"),
        {format_number(result_->score)});
    line(10, score, at(kWithScore), kMenuGold);
    line(11, rank_title(*registry_, episode, result_->score), at(kCareer), kMenuGold);
    if (!asking) return;

    const auto in_box = [&](const Rect& r) {
        return at(shifted(r, kNameBox.x, kNameBox.y));
    };
    line(12, registry_->text("high.labl.hst1", "High Score!"), in_box(kHighScore), kWhite);
    line(10, registry_->text("high.labl.hst2", "Please enter your name for the records:"),
         in_box(kEnterName), kMenuGold);
    const Rect field = in_box(kNameField);
    draw_outline(renderer_, field, kMenuGold);
    draw_aligned_line(renderer_, fonts_.get("seri", 14), name_ + "|",
                      {field.x + 8, field.y, field.w - 16, field.h}, kMenuGold,
                      TextAlign::Left);
}

void HighScoreScene::render_episodes() {
    list_.render(renderer_, sprites_, mouse_.held(Part::Up), mouse_.held(Part::Down),
                 [this](int i, const Rect& row) {
                     const std::string& id = episodes_[static_cast<std::size_t>(i)];
                     draw_episode_row(renderer_, fonts_, registry_->episodes().at(id), row);
                 });
}

void HighScoreScene::render_button(const std::string& label, const Rect& box, Part part) {
    draw_text_button(renderer_, fonts_.get("seri", 14), label, box, TextAlign::Centre,
                     mouse_.over(part), mouse_.held(part));
}

}  // namespace opente::ui
