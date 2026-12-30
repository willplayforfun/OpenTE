#include "gameplay/episode_map_view.h"

#include "ui/number_format.h"
#include "ui/rank_title.h"
#include "ui/scaling.h"
#include "ui/text_layout.h"

namespace opente::gameplay {
namespace {

constexpr SDL_Color kWhite        = {255, 255, 255, 255};
constexpr SDL_Color kRegionColor  = {252, 193, 66, 255};
constexpr SDL_Color kCaptionColor = {252, 189, 47, 255};

// The two buttons along the bottom and the panels they reveal on hover.
constexpr ui::Rect kScoresButton  = {96, 743, 328, 25};
constexpr ui::Rect kVictoryButton = {600, 743, 328, 25};
constexpr ui::Rect kVictoryPanel  = {39, 105, 542, 575};
constexpr ui::Rect kScoresPanel   = {448, 104, 542, 575};

}  // namespace

ui::Rect EpisodeMapView::region_button(const data::EpisodeRegion& region) const {
    constexpr int kW = 233;
    constexpr int kH = 47;
    int x = region.x - kW / 2;  // centred on the region's xcoo/ycoo
    if (x < 0) x = 5;
    if (x + kW > ui::kBaseW) x = ui::kBaseW - kW - 5;
    return screen(x, region.y - kH / 2, kW, kH);
}

int EpisodeMapView::region_at(int x, int y) const {
    const auto episode = registry_->episodes().find(episode_id_);
    if (episode == registry_->episodes().end()) return -1;
    const auto& regions = episode->second.regions;
    // Later buttons are drawn on top.
    for (int i = static_cast<int>(regions.size()) - 1; i >= 0; --i)
        if (region_button(regions[static_cast<std::size_t>(i)]).contains(x, y)) return i;
    return -1;
}

void EpisodeMapView::render(SDL_Renderer* renderer, render::FontCache& fonts,
                            const sim::GameSession& session, int canvas_w, int canvas_h) {
    origin_x_ = (canvas_w - ui::kBaseW) / 2;
    origin_y_ = (canvas_h - ui::kBaseH) / 2;
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);

    const auto it = registry_->episodes().find(episode_id_);
    if (it == registry_->episodes().end()) return;
    const data::Episode& episode = it->second;

    const SDL_Rect full = screen(0, 0, ui::kBaseW, ui::kBaseH).to_sdl();
    const render::Texture* art =
        sprites_->get("ui.a_ui.wmap." + episode.map_art + ".wmap");
    if (art) {
        SDL_RenderCopy(renderer, art->handle(), nullptr, &full);
    } else {
        SDL_SetRenderDrawColor(renderer, 0x88, 0x88, 0x88, 255);
        SDL_RenderFillRect(renderer, &full);
        ui::draw_line(renderer, fonts.get("clea", 12), "No map art yet for this episode",
                  screen(48, 33, 369, 25), kWhite, false, 1);
    }

    ui::draw_line(renderer, fonts.get("sans", 18),
              registry_->text("epis.blur." + episode_id_ + ".titl", episode.name),
              screen(156, 0, 713, 28), kCaptionColor, true, 2);

    const int hovered = region_at(mouse_x_, mouse_y_);
    for (std::size_t i = 0; i < episode.regions.size(); ++i) {
        ui::draw_line(renderer, fonts.get("seri", 18), episode.regions[i].name,
                  region_button(episode.regions[i]),
                  hovered == static_cast<int>(i) ? kWhite : kRegionColor, true, 3);
    }

    const ui::Rect scores = screen(kScoresButton.x, kScoresButton.y,
                                   kScoresButton.w, kScoresButton.h);
    const ui::Rect victory = screen(kVictoryButton.x, kVictoryButton.y,
                                    kVictoryButton.w, kVictoryButton.h);
    const bool on_scores = scores.contains(mouse_x_, mouse_y_);
    const bool on_victory = victory.contains(mouse_x_, mouse_y_);
    ui::draw_line(renderer, fonts.get("seri", 14), "Scores", scores,
              on_scores ? kWhite : kCaptionColor, true, 2);
    ui::draw_line(renderer, fonts.get("seri", 14),
              registry_->text("worl.labl.tips", "Victory Conditions"), victory,
              on_victory ? kWhite : kCaptionColor, true, 2);

    if (on_victory) render_victory(renderer, fonts);
    if (on_scores) render_scores(renderer, fonts, session);
}

/// The default "transparency" panel style: the map at half brightness under
/// the frame art.
void EpisodeMapView::render_panel(SDL_Renderer* renderer, const ui::Rect& panel) {
    ui::dim(renderer, panel);
    const SDL_Rect r = panel.to_sdl();
    if (const render::Texture* frame = sprites_->get("ui.a_ui.wmap.fram"))
        SDL_RenderCopy(renderer, frame->handle(), nullptr, &r);
}

void EpisodeMapView::render_victory(SDL_Renderer* renderer, render::FontCache& fonts) {
    const ui::Rect panel = screen(kVictoryPanel.x, kVictoryPanel.y,
                                  kVictoryPanel.w, kVictoryPanel.h);
    render_panel(renderer, panel);

    const std::string blurb = registry_->text("epis.blur." + episode_id_ + ".blur",
                                              "missing episode blurb");
    const ui::Rect box = {panel.x + 14, panel.y + 10, 512, 550};
    render::BitmapFont* font = ui::fit_font(fonts, blurb, box.w, panel.h - 2 * 20);
    ui::draw_paragraph(renderer, font, blurb, box, kWhite, 2);
}

void EpisodeMapView::render_scores(SDL_Renderer* renderer, render::FontCache& fonts,
                                   const sim::GameSession& session) {
    const ui::Rect panel = screen(kScoresPanel.x, kScoresPanel.y,
                                  kScoresPanel.w, kScoresPanel.h);
    render_panel(renderer, panel);
    render::BitmapFont* font = fonts.get("clea", 11);

    std::string date = registry_->text("worl.labl.scor", "Scores as of [1 date]");
    ui::replace_token(date, "[1 date]", ui::format_year(*registry_, session.year()));
    ui::draw_line(renderer, font, date, {panel.x + 26, panel.y + 24, 505, 25}, kWhite, true, 2);
    render_rows(renderer, font, session, panel);

    ui::draw_paragraph(renderer, font, registry_->text("worl.labl.wsco"),
                   {panel.x + 328, panel.y + 95, 198, 185}, kWhite, 2);
    ui::draw_paragraph(renderer, font,
                   registry_->text("epis.blur." + episode_id_ + ".spec"),
                   {panel.x + 328, panel.y + 296, 198, 232}, kWhite, 2);

    const auto it = registry_->episodes().find(episode_id_);
    if (it == registry_->episodes().end()) return;
    std::string rank = registry_->text("worl.labl.rank");
    ui::replace_token(rank, "[1 score]", ui::format_number(it->second.rank * 100));
    ui::draw_line(renderer, font, rank, {panel.x + 22, panel.y + 528, 505, 25}, kWhite, true, 2);
}

/// A block for each family: its name and rank in its colour, then what it is
/// worth, what it has scored specially and the sum.
void EpisodeMapView::render_rows(SDL_Renderer* renderer, render::BitmapFont* font,
                                 const sim::GameSession& session, const ui::Rect& panel) {
    const auto it = registry_->episodes().find(episode_id_);
    if (it == registry_->episodes().end()) return;

    constexpr int kRowH = 113;
    int y = panel.y + 64 + 31;
    for (const sim::Player& player : session.players()) {
        const sim::Score score = session.score_of(player.number);
        const int x = panel.x + 14 + 4;

        const bool human = player.number == session.human().number;
        std::string name = registry_->text(human ? "worl.labl.pnam" : "worl.labl.name",
                                           human ? "[1 name], [2 rank]  (Player)"
                                                 : "[1 name], [2 rank]");
        name = ui::fill_placeholders(
            name, {player.family, ui::rank_title(*registry_, it->second, score.total())});
        const std::array<int, 3> rgb =
            registry_->map_color("pla" + std::to_string(player.colour));
        const SDL_Color colour{static_cast<Uint8>(rgb[0]), static_cast<Uint8>(rgb[1]),
                               static_cast<Uint8>(rgb[2]), 255};
        ui::draw_line(renderer, font, name, {x + 8, y + 8, 293, 25}, colour, false, 2);

        const auto row = [&](int dy, const char* key, const char* label, int value) {
            ui::draw_line(renderer, font, registry_->text(key, label), {x + 8, y + dy, 153, 25},
                          kWhite, false, 2);
            ui::draw_line(renderer, font, ui::format_number(value), {x + 168, y + dy, 133, 25},
                          kWhite, false, 2);
        };
        row(32, "worl.labl.weal", "Wealth:", score.wealth);
        row(56, "worl.labl.spec", "Special:", score.special);
        row(80, "worl.labl.tota", "Total:", score.total());
        y += kRowH;
    }
}

}  // namespace opente::gameplay
