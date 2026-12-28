#include "gameplay/resource_window.h"

#include "data/building_id.h"
#include "gameplay/commodity_hint.h"
#include "ui/palette.h"
#include "ui/sprite_draw.h"

namespace opente::gameplay {

namespace {

using ui::blit;
using ui::kGold;
using ui::kWhite;

constexpr SDL_Point kSize = {256, 165};
constexpr int kFillW = 189;

}  // namespace

ResourceWindow::ResourceWindow(const Context& context, const Place& place, SDL_Point anchor)
    : MapWindow(context, place, anchor, kSize) {}

SDL_Point ResourceWindow::size() const { return kSize; }

std::string ResourceWindow::commodity() const {
    const world::PlacedBuilding* shown = building();
    if (!shown) return "";
    const std::string tag = data::building_tag(shown->id);
    for (const auto& [id, entry] : registry_->episode(session_->episode_id()).commodities)
        if (entry.produced_by_building == tag) return id;
    return "";
}

void ResourceWindow::render(SDL_Renderer* renderer, ui::FontCache& fonts) const {
    const world::PlacedBuilding* shown = building();
    if (!shown) return;
    blit(renderer, *sprites_, "ui.a_ui.reso.back", bounds_.x, bounds_.y);
    draw_title(renderer, fonts, registry_->building(shown->id).name);

    const sim::Member* member =
        session_->economy().member_at(place().region, place().x, place().y);
    const sim::Line* line = member && !member->lines.empty() ? &member->lines.front() : nullptr;
    draw_text(renderer, fonts.get("sans", 11),
              registry_->text(line && line->on ? "reso.labl.acti" : "reso.labl.inac"),
              at(38, 58, 195, 20), kWhite);

    const std::string good = commodity();
    if (!good.empty()) {
        blit(renderer, *sprites_, ui::commodity_icon(*sprites_, good), bounds_.x + 38,
             bounds_.y + 85);
        draw_text(renderer, fonts.get("sans", 10), registry_->commodity(good).name,
                  at(70, 87, 163, 20), kGold);
    }

    // How much of the unit in hand is done.
    blit(renderer, *sprites_, "ui.a_ui.comm.item.demb", bounds_.x + 33, bounds_.y + 122);
    if (line && line->duration > 0) {
        const int done = kFillW * (line->duration - line->countdown) / line->duration;
        if (done > 0)
            blit(renderer, *sprites_, "ui.a_ui.comm.item.demf", bounds_.x + 34,
                 bounds_.y + 123, done);
    }
}

std::string ResourceWindow::hint(int x, int y) const {
    if (gone() || !bounds_.contains(x, y)) return "";
    if (at(33, 122, 191, 10).contains(x, y)) return registry_->text("reso.hint.fram");
    const std::string good = commodity();
    if (good.empty() || !at(38, 85, 195, 23).contains(x, y)) return "";
    return commodity_hint(*registry_, registry_->episode(session_->episode_id()),
                          session_->world().region(place().region).culture_set(), good);
}

}  // namespace opente::gameplay
