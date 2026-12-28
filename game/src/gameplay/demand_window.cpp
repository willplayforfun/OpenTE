#include "gameplay/demand_window.h"

#include "gameplay/commodity_hint.h"
#include "ui/palette.h"
#include "ui/sprite_draw.h"
#include "ui/text_layout.h"

namespace opente::gameplay {

namespace {

using ui::blit;
using ui::kGold;
using ui::kWhite;

// The taller window has room for the text under the list.
constexpr SDL_Point kShort = {256, 238};
constexpr SDL_Point kTall = {256, 294};
constexpr int kListX = 15, kListY = 71, kListW = 230, kListH = 150;
constexpr int kRowH = 30;

/// A building id without its culture.
std::string tag_of(const std::string& id) { return id.substr(id.find('.') + 1); }

}  // namespace

DemandWindow::DemandWindow(const Context& context, const Place& place, SDL_Point anchor)
    : MapWindow(context, place, anchor, kShort) {}

SDL_Point DemandWindow::size() const { return footer().empty() ? kShort : kTall; }

std::vector<sim::DemandRow> DemandWindow::rows() const {
    const world::PlacedBuilding* shown = building();
    return shown ? session_->demand_rows(place().region, *shown) : std::vector<sim::DemandRow>{};
}

std::string DemandWindow::footer() const {
    const world::PlacedBuilding* shown = building();
    if (!shown) return "";
    const std::string tag = tag_of(shown->id);
    if (tag == "dwel") return registry_->text("dmnd.labl.dtip");

    const std::vector<std::string> guards = session_->allowed_guards(tag);
    if (guards.empty()) return "";
    std::string text = registry_->text(guards.size() == 1 ? "dmnd.labl.guar"
                                                          : "dmnd.labl.guas");
    for (std::size_t i = 0; i < guards.size(); ++i) {
        if (i > 0) text += ", ";
        text += registry_->guard(guards[i]).combat.name;
    }
    return text;
}

void DemandWindow::place_list() {
    list_.set(at(kListX, kListY, kListW, kListH), static_cast<int>(rows().size()) * kRowH,
              kRowH);
}

void DemandWindow::render(SDL_Renderer* renderer, ui::FontCache& fonts) const {
    const world::PlacedBuilding* shown = building();
    if (!shown) return;
    const std::string under = footer();
    blit(renderer, *sprites_, under.empty() ? "ui.a_ui.dmnd.sbac" : "ui.a_ui.dmnd.bbac",
         bounds_.x, bounds_.y);
    draw_title(renderer, fonts, registry_->building(shown->id).name);
    draw_text(renderer, fonts.get("sans", 10), registry_->text("dmnd.labl.dema"),
              at(14, 47, 209, 20), kWhite);

    const SDL_Rect clip = list_.box().to_sdl();
    SDL_RenderSetClipRect(renderer, &clip);
    int y = list_.box().y - list_.offset();
    for (const sim::DemandRow& row : rows()) {
        if (y + kRowH > clip.y && y < clip.y + clip.h) {
            const int x = list_.box().x;
            blit(renderer, *sprites_, ui::commodity_icon(*sprites_, row.commodity), x + 3, y + 3);
            // The level's picture stands on the bottom of its box.
            const std::string level = "ui.a_ui.dmnd.lev" + std::to_string(row.level);
            if (const render::Texture* picture = sprites_->get(level))
                blit(renderer, *sprites_, level, x + 28, y + 2 + 26 - picture->height());
            draw_text(renderer, fonts.get("sans", 10),
                      registry_->commodity(row.commodity).name,
                      {x + 60, y + 6, 145, 20}, kGold);
        }
        y += kRowH;
    }
    SDL_RenderSetClipRect(renderer, nullptr);
    list_.render_bar(renderer, *sprites_);

    if (under.empty()) return;
    if (render::BitmapFont* font = fonts.get("sans", 9))
        ui::draw_paragraph(renderer, font, under, at(14, 225, 230, 62), kWhite, 1);
}

std::string DemandWindow::hint(int x, int y) const {
    if (gone() || !list_.box().contains(x, y)) return "";
    const std::vector<sim::DemandRow> listed = rows();
    const int down = y - list_.box().y + list_.offset();
    const std::size_t index = static_cast<std::size_t>(down / kRowH);
    // Only the good's icon has one.
    const int in_x = x - list_.box().x, in_y = down % kRowH;
    if (index >= listed.size() || in_x < 3 || in_x >= 26 || in_y < 3 || in_y >= 26) return "";
    return commodity_hint(*registry_, registry_->episode(session_->episode_id()),
                          session_->world().region(place().region).culture_set(),
                          listed[index].commodity);
}

}  // namespace opente::gameplay
