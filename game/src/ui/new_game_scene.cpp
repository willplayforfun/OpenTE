#include "ui/new_game_scene.h"

#include <algorithm>

#include "render/font.h"
#include "ui/episode_list.h"
#include "ui/palette.h"
#include "ui/player_colour.h"
#include "ui/scaling.h"
#include "ui/sprite_draw.h"
#include "ui/text_layout.h"

namespace opente::ui {

namespace {

constexpr Rect kUp = {779, 60, 78, 27};

constexpr Rect kCancelList = {639, 679, 114, 25};
constexpr Rect kInfo = {771, 679, 114, 25};
constexpr Rect kSelect = {903, 679, 106, 25};
constexpr Rect kCancelFamily = {639, 743, 114, 25};
constexpr Rect kBegin = {860, 743, 106, 25};
constexpr Rect kOptions = {750, 743, 106, 25};  // between the two
// Above those buttons.
constexpr Rect kOptionsPanel = {556, 476, 452, 252};
constexpr Rect kOptionsContent = {kOptionsPanel.x + 26, kOptionsPanel.y + 18,
                                  kOptionsPanel.w - 52, kOptionsPanel.h - 36};

// The panel of the other families, in the middle of the screen.
constexpr Rect kOpponentsPanel = {212, 96, 600, 560};
constexpr Rect kOpponentsContent = {kOpponentsPanel.x + 30, kOpponentsPanel.y + 20,
                                    kOpponentsPanel.w - 60, kOpponentsPanel.h - 40};

constexpr Rect kInfoPanel = {34, 96, 542, 575};
constexpr Rect kInfoText = {kInfoPanel.x + 14, kInfoPanel.y + 10, 512, 550};

constexpr Rect kInstruction = {208, 0, 609, 28};
constexpr Rect kTitle = {8, 740, 609, 28};
constexpr SDL_Point kPicker = {8, 10};
constexpr int kColours = 4;
// Within the picker's frame.
constexpr Rect colour_slot(int colour) {
    constexpr int kX[kColours] = {11, 56, 101, 146};
    return {kPicker.x + kX[colour - 1], kPicker.y + 15, 48, 40};
}

}  // namespace

NewGameScene::NewGameScene(SDL_Renderer* renderer, const data::DataRegistry& registry,
                           audio::AudioSystem& audio, const input::KeyBindings& keys,
                           sim::GamePreferences& preferences, const core::UserSettings& user,
                           std::function<void()> on_changed)
    : renderer_(renderer),
      registry_(&registry),
      audio_(&audio),
      keys_(&keys),
      sprites_(renderer, registry),
      preferences_(&preferences),
      on_changed_(std::move(on_changed)),
      user_(&user),
      list_(episode_list(kUp)) {
    SDL_RenderSetLogicalSize(renderer_, kBaseW, kBaseH);
    fonts_.init(renderer_, registry.game_data_dir() / "fonts");
    stone_ = load_stone(renderer_, registry);

    for (const auto& [id, episode] : registry.episodes())
        if (episode.list_order >= 0 && !episode.players.empty()) episodes_.push_back(id);
    sort_by_list_order(registry, episodes_);
    list_.set_count(static_cast<int>(episodes_.size()));
    list_.select(0);
}

NewGameScene::~NewGameScene() {
    SDL_RenderSetLogicalSize(renderer_, 0, 0);
}

const std::string& NewGameScene::selected_id() const {
    return episodes_[static_cast<std::size_t>(list_.selected())];
}

const data::Episode& NewGameScene::selected_episode() const {
    return registry_->episodes().at(selected_id());
}

Rect NewGameScene::family_label(int index) const {
    const data::EpisodePlayer& player =
        selected_episode().players[static_cast<std::size_t>(index)];
    render::BitmapFont* font = fonts_.get("seri", 12);
    if (!font) return {};
    const int w = font->measure_text(player.family.c_str());
    const int h = cell_height(*font);
    // Centred on the record's point, kept on screen.
    return {std::clamp(player.x - w / 2, 0, kBaseW - w),
            std::clamp(player.y - h / 2, 0, kBaseH - h), w, h};
}

NewGameScene::Hit NewGameScene::hit(int x, int y) const {
    if (screen_ == Screen::Episodes) {
        if (list_.on_up(x, y)) return {Part::Up};
        if (list_.on_down(x, y)) return {Part::Down};
        if (kCancelList.contains(x, y)) return {Part::Cancel};
        if (list_.count() == 0) return {};
        if (kInfo.contains(x, y)) return {Part::Info};
        if (kSelect.contains(x, y)) return {Part::Select};
        const int row = list_.row_at(x, y);
        if (row >= 0) return {Part::Row, row};
        return {};
    }
    if (kCancelFamily.contains(x, y)) return {Part::Cancel};
    if (kBegin.contains(x, y)) return {Part::Begin};
    if (kOptions.contains(x, y)) return {Part::Options};
    // The panel hides what is under it.
    if (options_shown_ && kOptionsPanel.contains(x, y)) return {};
    for (int colour = 1; colour <= kColours; ++colour)
        if (colour_slot(colour).contains(x, y)) return {Part::Colour, colour};
    const int families = static_cast<int>(selected_episode().players.size());
    for (int i = families - 1; i >= 0; --i)  // later ones are drawn on top
        if (family_label(i).contains(x, y)) return {Part::Family, i};
    return {};
}

void NewGameScene::activate(const Hit& target) {
    // The buttons that move between the screens, and the family and colour picks,
    // have the menu sound on top of the button click.
    if (target.part == Part::Select || target.part == Part::Begin || target.part == Part::Cancel ||
        target.part == Part::Family || target.part == Part::Colour)
        audio_->play(audio::Cue::MenuClick);

    switch (target.part) {
    case Part::Row: list_.select(target.index); break;
    case Part::Up: list_.scroll(-1); break;
    case Part::Down: list_.scroll(1); break;
    case Part::Select:
        info_shown_ = false;
        screen_ = Screen::Family;
        family_ = 0;
        colour_ = 1;
        opponent_.fill(user_->default_opponent);
        difficulty_.fill(user_->default_difficulty);
        break;
    case Part::Cancel:
        if (screen_ == Screen::Family) {
            screen_ = Screen::Episodes;
            show_options(false);
        } else {
            wants_cancel_ = true;
        }
        break;
    case Part::Options: show_options(!options_shown_); break;
    case Part::Family: family_ = target.index; break;
    case Part::Colour: colour_ = target.index; break;
    case Part::Begin:
        chosen_ = sim::NewGameSettings{selected_id(), family_, colour_, 0, *preferences_,
                                       rivals()};
        break;
    case Part::Info: info_shown_ = !info_shown_; break;
    case Part::None:
        break;
    }
}

void NewGameScene::click(const Hit& target, int clicks) {
    if (target.part == Part::Row && target.index == list_.selected() && clicks >= 2)
        activate({Part::Select});
    else
        activate(target);
}

void NewGameScene::show_options(bool show) {
    options_shown_ = show;
    if (!show) {
        options_.clear();
        return;
    }
    const auto text = [this](const char* key, const char* fallback) {
        return registry_->text(std::string("pref.labl.") + key, fallback);
    };
    options_.set_rows(
        {OptionRow::heading(text("ga_p", "Game Options")),
         OptionRow::toggle(text("comb", "Disable Combat"), preferences_->combat, true),
         OptionRow::toggle(text("revt", "Turn off random events"), preferences_->random_events,
                           true),
         OptionRow::toggle(text("fevt", "Turn off historical events"),
                           preferences_->historical_events, true),
         OptionRow::button("Opponent Families", open_opponents_)},
        kOptionsContent, fonts_);
}

void NewGameScene::show_opponents(bool show) {
    opponents_shown_ = show;
    open_opponents_ = close_opponents_ = false;
    if (show)
        fill_opponents();
    else
        opponents_.clear();
}

void NewGameScene::fill_opponents() {
    const data::Episode& episode = selected_episode();
    std::vector<OptionRow> rows{OptionRow::heading("Opponent Families")};
    if (episode.no_ai) {
        rows.push_back(OptionRow::note("This episode has no opponent families."));
    } else {
        const int families = std::min(static_cast<int>(episode.players.size()),
                                      sim::Advances::kMaxFamilies);
        for (int i = 0; i < families; ++i) {
            if (i == family_) continue;
            const auto at = static_cast<std::size_t>(i);
            rows.push_back(OptionRow::heading(episode.players[at].family));
            rows.push_back(OptionRow::choice("Opponent", opponent_[at], 0,
                                             {"None", "Classic", "New"}));
            OptionRow difficulty = OptionRow::choice("Difficulty", difficulty_[at], 0,
                                                     {"Easy", "Medium", "Hard"});
            difficulty.enabled = opponent_[at] == static_cast<int>(core::Opponent::New);
            rows.push_back(std::move(difficulty));
        }
    }
    rows.push_back(OptionRow::button("Done", close_opponents_));
    opponents_.set_rows(std::move(rows), kOpponentsContent, fonts_);
}

void NewGameScene::handle_opponents(const SDL_Event& event) {
    if (event.type == SDL_KEYDOWN && !event.key.repeat &&
        keys_->action(event.key) == input::Action::Back) {
        show_opponents(false);
        return;
    }
    if (!opponents_.handle_event(event, *audio_)) return;
    if (close_opponents_)
        show_opponents(false);
    else
        fill_opponents();  // the difficulty goes with what was picked
}

std::vector<sim::Rival> NewGameScene::rivals() const {
    std::vector<sim::Rival> rivals;
    for (std::size_t i = 0; i < opponent_.size(); ++i) {
        const auto picked = static_cast<core::Opponent>(opponent_[i]);
        rivals.push_back({.present = picked != core::Opponent::None,
                          .kind = picked == core::Opponent::Classic ? sim::FamilyKind::Classic
                                                                    : sim::FamilyKind::New,
                          .difficulty = static_cast<sim::Difficulty>(difficulty_[i])});
    }
    return rivals;
}

bool NewGameScene::handle_event(const SDL_Event& event) {
    // The opponent panel covers the screen's own controls while it is up.
    if (opponents_shown_) {
        handle_opponents(event);
        return false;
    }
    if (options_shown_ && options_.handle_event(event, *audio_)) {
        if (open_opponents_) {
            show_opponents(true);
            mouse_.reset();
            return false;
        }
        if (on_changed_) on_changed_();
    }
    // Escape closes the options or the information box, or goes back a screen
    // like Cancel.
    if (event.type == SDL_KEYDOWN && !event.key.repeat &&
        keys_->action(event.key) == input::Action::Back) {
        if (options_shown_)
            show_options(false);
        else if (info_shown_)
            info_shown_ = false;
        else
            activate({Part::Cancel});
        mouse_.reset();
    }
    mouse_.handle_event(
        event, *audio_, [this](int x, int y) { return hit(x, y); },
        [this](const Hit& target, int clicks) { click(target, clicks); });
    return false;
}

void NewGameScene::update(float dt) {
    mouse_.update(dt, *audio_, list_.can_scroll(mouse_.held(Part::Up) ? -1 : 1),
                  [this](const Hit& target, int) { activate(target); });
}

void NewGameScene::render_button(const std::string& label, const Rect& box, TextAlign align,
                                 Part part) {
    draw_text_button(renderer_, fonts_.get("seri", 14), label, box, align, mouse_.over(part),
                     mouse_.held(part));
}

void NewGameScene::render() {
    SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 255);
    SDL_RenderClear(renderer_);
    if (episodes_.empty()) {
        render_button(registry_->text("newg.labl.exit", "Cancel"), kCancelList,
                      TextAlign::Left, Part::Cancel);
    } else if (screen_ == Screen::Episodes) {
        render_episodes();
    } else {
        render_family();
    }
}

void NewGameScene::render_episodes() {
    // The selected episode's map, with the list's side darkened in the art.
    blit(renderer_, sprites_, "ui.a_ui.wmap." + selected_episode().map_art + ".dark", 0, 0);

    list_.render(renderer_, sprites_, mouse_.held(Part::Up), mouse_.held(Part::Down),
                 [this](int i, const Rect& row) {
                     const std::string& id = episodes_[static_cast<std::size_t>(i)];
                     draw_episode_row(renderer_, fonts_, registry_->episodes().at(id), row);
                 });

    render_button(registry_->text("newg.labl.exit", "Cancel"), kCancelList, TextAlign::Left,
                  Part::Cancel);
    render_button(registry_->text("newg.labl.tips", "Info"), kInfo, TextAlign::Centre,
                  Part::Info);
    render_button(registry_->text("newg.labl.sele", "Select"), kSelect, TextAlign::Right,
                  Part::Select);

    if (info_shown_ || mouse_.over(Part::Info)) render_info();
}

void NewGameScene::render_info() {
    dim(renderer_, kInfoPanel);
    blit(renderer_, sprites_, "ui.a_ui.wmap.fram", kInfoPanel.x, kInfoPanel.y);

    const std::string text =
        registry_->text("epis.blur." + selected_id() + ".blur", "missing episode blurb");
    render::BitmapFont* font = fit_font(fonts_, text, kInfoText.w, kInfoText.h);
    draw_paragraph(renderer_, font, text, kInfoText, kWhite, 2);
}

void NewGameScene::render_family() {
    const data::Episode& episode = selected_episode();
    const std::string& id = selected_id();
    blit(renderer_, sprites_, "ui.a_ui.wmap." + episode.map_art + ".wmap", 0, 0);

    render::BitmapFont* region_font = fonts_.get("sans", 24);
    if (region_font) {
        const int h = cell_height(*region_font);
        for (const data::EpisodeRegion& region : episode.regions) {
            const int w = region_font->measure_text(region.name.c_str());
            draw_line(renderer_, region_font, region.name,
                                {std::clamp(region.x - w / 2, 0, kBaseW - w),
                                 std::clamp(region.y - h / 2, 0, kBaseH - h), w, h},
                                kWhite, false, 2);
        }
    }

    const SDL_Color chosen = player_colour(*registry_, colour_);
    for (int i = 0; i < static_cast<int>(episode.players.size()); ++i) {
        draw_line(renderer_, fonts_.get("seri", 12),
                            episode.players[static_cast<std::size_t>(i)].family,
                            family_label(i), i == family_ ? chosen : kWhite, false, 2);
    }

    dim(renderer_, {kPicker.x, kPicker.y, 208, 73});
    blit(renderer_, sprites_, "ui.a_ui.wmap.sfra", kPicker.x, kPicker.y);
    for (int colour = 1; colour <= kColours; ++colour) {
        const Rect slot = colour_slot(colour);
        const std::string leaf = "pla" + std::to_string(colour);
        blit(renderer_, sprites_, "ui.a_ui.mark.qmer." + leaf, slot.x + 6, slot.y + 8);
        blit(renderer_, sprites_, "ui.a_ui.mark.qbui." + leaf, slot.x + 16, slot.y + 9);
        if (colour == colour_) draw_outline(renderer_, slot, kMenuGold, 3);
    }

    draw_line(renderer_, fonts_.get("sans", 18),
                        registry_->text("newg.labl.inst", "Select Family Name and Color"),
                        kInstruction, kMenuGold, true, 2);
    draw_line(renderer_, fonts_.get("sans", 18),
                        registry_->text("epis.blur." + id + ".titl", episode.name), kTitle,
                        kMenuGold, false, 2);
    render_button(registry_->text("newg.labl.exit", "Cancel"), kCancelFamily, TextAlign::Left,
                  Part::Cancel);
    render_button(registry_->text("newg.labl.begi", "Begin"), kBegin, TextAlign::Right,
                  Part::Begin);
    render_button(registry_->text("pref.labl.titl", "Options"), kOptions, TextAlign::Centre,
                  Part::Options);
    if (options_shown_) render_options();
    if (opponents_shown_) render_opponents();
}

void NewGameScene::render_opponents() {
    draw_stone_panel(renderer_, stone_, kOpponentsPanel);
    opponents_.render(renderer_, fonts_);
}

void NewGameScene::render_options() {
    draw_stone_panel(renderer_, stone_, kOptionsPanel);
    options_.render(renderer_, fonts_);
}

}  // namespace opente::ui
