#include "ui/new_game_scene.h"

#include <algorithm>

#include "render/font.h"
#include "ui/palette.h"
#include "ui/scaling.h"
#include "ui/sprite_draw.h"
#include "ui/text_layout.h"

namespace opente::ui {

namespace {

constexpr Rect kList = {640, 100, 369, 528};
constexpr int kRowH = 66;
constexpr int kRows = kList.h / kRowH;
constexpr Rect kUp = {779, 60, 78, 27};
constexpr Rect kDown = {786, 641, 76, 26};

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

enum Align { kLeft, kCentre, kRight };

}  // namespace

NewGameScene::NewGameScene(SDL_Renderer* renderer, const data::DataRegistry& registry,
                           audio::AudioSystem& audio, const input::KeyBindings& keys,
                           sim::GamePreferences& preferences, std::function<void()> on_changed)
    : renderer_(renderer),
      registry_(&registry),
      audio_(&audio),
      keys_(&keys),
      sprites_(renderer, registry),
      preferences_(&preferences),
      on_changed_(std::move(on_changed)) {
    SDL_RenderSetLogicalSize(renderer_, kBaseW, kBaseH);
    fonts_.init(renderer_, registry.game_data_dir() / "fonts");
    stone_ = render::Texture::load(
        renderer_, registry.game_data_dir() / "sprites" / "ui" / "main" / "brik.png");

    for (const auto& [id, episode] : registry.episodes())
        if (episode.list_order >= 0 && !episode.players.empty()) episodes_.push_back(id);
    std::sort(episodes_.begin(), episodes_.end(),
              [&](const std::string& a, const std::string& b) {
                  return registry_->episodes().at(a).list_order <
                         registry_->episodes().at(b).list_order;
              });
}

NewGameScene::~NewGameScene() {
    SDL_RenderSetLogicalSize(renderer_, 0, 0);
}

const data::Episode& NewGameScene::selected_episode() const {
    return registry_->episodes().at(episodes_[static_cast<std::size_t>(selected_)]);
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
        const int count = static_cast<int>(episodes_.size());
        if (first_row_ > 0 && kUp.contains(x, y)) return {Part::Up};
        if (first_row_ + kRows < count && kDown.contains(x, y)) return {Part::Down};
        if (kCancelList.contains(x, y)) return {Part::Cancel};
        if (count == 0) return {};
        if (kInfo.contains(x, y)) return {Part::Info};
        if (kSelect.contains(x, y)) return {Part::Select};
        if (kList.contains(x, y)) {
            const int row = first_row_ + (y - kList.y) / kRowH;
            if (row < count) return {Part::Row, row};
        }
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

bool NewGameScene::is_button(Part part) {
    // The list's information box is not.
    return part != Part::None && part != Part::Info;
}

void NewGameScene::activate(const Hit& target) {
    // The buttons that move between the screens, and the family and colour picks,
    // have the menu sound on top of the button click.
    if (target.part == Part::Select || target.part == Part::Begin || target.part == Part::Cancel ||
        target.part == Part::Family || target.part == Part::Colour)
        audio_->play(audio::Cue::MenuClick);

    switch (target.part) {
    case Part::Row: selected_ = target.index; break;
    case Part::Up: --first_row_; break;
    case Part::Down: ++first_row_; break;
    case Part::Select:
        info_shown_ = false;
        screen_ = Screen::Family;
        family_ = 0;
        colour_ = 1;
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
        chosen_ = sim::NewGameSettings{episodes_[static_cast<std::size_t>(selected_)],
                                       family_, colour_, 0, *preferences_};
        break;
    case Part::Info: info_shown_ = !info_shown_; break;
    case Part::None:
        break;
    }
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
    OptionRow opponents = OptionRow::toggle(
        text("aiii", "Disable opponent merchant families"), no_opponents_, false);
    opponents.enabled = false;
    options_.set_rows(
        {OptionRow::heading(text("ga_p", "Game Options")),
         OptionRow::toggle(text("comb", "Disable Combat"), preferences_->combat, true),
         OptionRow::toggle(text("revt", "Turn off random events"), preferences_->random_events,
                           true),
         OptionRow::toggle(text("fevt", "Turn off historical events"),
                           preferences_->historical_events, true),
         std::move(opponents),
         OptionRow::note("There are no opponent families yet.")},
        kOptionsContent, fonts_);
}

bool NewGameScene::handle_event(const SDL_Event& event) {
    if (options_shown_ && options_.handle_event(event, *audio_) && on_changed_) on_changed_();
    switch (event.type) {
    case SDL_KEYDOWN:
        // Escape closes the options or the information box, or goes back a
        // screen like Cancel.
        if (keys_->action(event.key) == input::Action::Back && !event.key.repeat) {
            if (options_shown_)
                show_options(false);
            else if (info_shown_)
                info_shown_ = false;
            else
                activate({Part::Cancel});
            hovered_ = pressed_ = {};
        }
        break;
    case SDL_MOUSEMOTION:
        hovered_ = hit(event.motion.x, event.motion.y);
        break;
    case SDL_MOUSEBUTTONDOWN:
        if (event.button.button == SDL_BUTTON_LEFT) {
            pressed_ = hit(event.button.x, event.button.y);
            if (is_button(pressed_.part)) audio_->button_down();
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
            if (target == pressed_) {
                if (is_button(target.part)) audio_->button_up();
                // Double-clicking the selected episode is the same as Select.
                if (target.part == Part::Row && target.index == selected_ &&
                    event.button.clicks >= 2)
                    activate({Part::Select});
                else if (!arrow)
                    activate(target);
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

void NewGameScene::update(float dt) {
    const bool arrow = pressed_.part == Part::Up || pressed_.part == Part::Down;
    // `hovered_` is as of the last movement, so the ends of the list are checked too.
    const bool at_end = pressed_.part == Part::Up
                            ? first_row_ <= 0
                            : first_row_ + kRows >= static_cast<int>(episodes_.size());
    if (!arrow || !(hovered_ == pressed_) || at_end || !repeat_.due(dt)) return;
    audio_->button_down();
    activate(pressed_);
}

void NewGameScene::render_button(const std::string& label, const Rect& box, int align,
                                 Part part) {
    render::BitmapFont* font = fonts_.get("seri", 14);
    if (!font) return;
    const int w = font->measure_text(label.c_str());
    Rect line = box;
    line.w = w;
    if (align == kCentre) line.x += (box.w - w) / 2;
    if (align == kRight) line.x += box.w - w - 4;
    if (pressed_.part == part) {
        ++line.x;
        ++line.y;
    }
    const bool lit = hovered_.part == part || pressed_.part == part;
    draw_line(renderer_, font, label, line, lit ? kWhite : kMenuGold, false, 2);
}

void NewGameScene::render() {
    SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 255);
    SDL_RenderClear(renderer_);
    if (episodes_.empty()) {
        render_button(registry_->text("newg.labl.exit", "Cancel"), kCancelList, kLeft,
                      Part::Cancel);
    } else if (screen_ == Screen::Episodes) {
        render_episodes();
    } else {
        render_family();
    }
}

void NewGameScene::render_episodes() {
    // The selected episode's map, with the list's side darkened in the art.
    blit(renderer_, sprites_, "ui.a_ui.wmap." + selected_episode().map_art + ".dark", 0, 0);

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
                const SDL_Rect edge{row.x + inset, row.y + inset, row.w - 2 * inset,
                                    row.h - 2 * inset};
                SDL_RenderDrawRect(renderer_, &edge);
            }
        }
        draw_line(renderer_, fonts_.get("seri", 14), episode.name,
                            {kList.x + 8, y + 9, 337, 20}, kMenuGold, true, 2);
        draw_line(renderer_, fonts_.get("sans", 10), episode.desc,
                            {kList.x + 8, y + 30, 337, 20}, kMenuGold, true, 2);
    }

    if (first_row_ > 0)
        blit_frame(renderer_, sprites_, "ui.a_ui.main.stup", pressed_.part == Part::Up, kUp);
    if (first_row_ + kRows < count)
        blit_frame(renderer_, sprites_, "ui.a_ui.main.stdn", pressed_.part == Part::Down, kDown);

    render_button(registry_->text("newg.labl.exit", "Cancel"), kCancelList, kLeft,
                  Part::Cancel);
    render_button(registry_->text("newg.labl.tips", "Info"), kInfo, kCentre, Part::Info);
    render_button(registry_->text("newg.labl.sele", "Select"), kSelect, kRight,
                  Part::Select);

    if (info_shown_ || hovered_.part == Part::Info) render_info();
}

void NewGameScene::render_info() {
    dim(renderer_, kInfoPanel);
    blit(renderer_, sprites_, "ui.a_ui.wmap.fram", kInfoPanel.x, kInfoPanel.y);

    const std::string text = registry_->text(
        "epis.blur." + episodes_[static_cast<std::size_t>(selected_)] + ".blur",
        "missing episode blurb");
    render::BitmapFont* font = fit_font(fonts_, text, kInfoText.w, kInfoText.h);
    draw_paragraph(renderer_, font, text, kInfoText, kWhite, 2);
}

void NewGameScene::render_family() {
    const data::Episode& episode = selected_episode();
    const std::string& id = episodes_[static_cast<std::size_t>(selected_)];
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

    const std::array<int, 3> rgb = registry_->map_color("pla" + std::to_string(colour_));
    const SDL_Color chosen{static_cast<Uint8>(rgb[0]), static_cast<Uint8>(rgb[1]),
                           static_cast<Uint8>(rgb[2]), 255};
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
        if (colour != colour_) continue;
        SDL_SetRenderDrawColor(renderer_, kMenuGold.r, kMenuGold.g, kMenuGold.b, 255);
        for (int inset = 0; inset < 3; ++inset) {
            const SDL_Rect edge{slot.x + inset, slot.y + inset, slot.w - 2 * inset,
                                slot.h - 2 * inset};
            SDL_RenderDrawRect(renderer_, &edge);
        }
    }

    draw_line(renderer_, fonts_.get("sans", 18),
                        registry_->text("newg.labl.inst", "Select Family Name and Color"),
                        kInstruction, kMenuGold, true, 2);
    draw_line(renderer_, fonts_.get("sans", 18),
                        registry_->text("epis.blur." + id + ".titl", episode.name), kTitle,
                        kMenuGold, false, 2);
    render_button(registry_->text("newg.labl.exit", "Cancel"), kCancelFamily, kLeft,
                  Part::Cancel);
    render_button(registry_->text("newg.labl.begi", "Begin"), kBegin, kRight, Part::Begin);
    render_button(registry_->text("pref.labl.titl", "Options"), kOptions, kCentre,
                  Part::Options);
    if (options_shown_) render_options();
}

void NewGameScene::render_options() {
    draw_stone_panel(renderer_, stone_, kOptionsPanel);
    options_.render(renderer_, fonts_);
}

}  // namespace opente::ui
