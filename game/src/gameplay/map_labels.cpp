#include "gameplay/map_labels.h"

#include <iterator>
#include <map>

#include "gameplay/map_renderer.h"
#include "sim/game_session.h"
#include "ui/text_layout.h"

namespace opente::gameplay {

namespace {

constexpr int kBoxH = 25;  // each name is centred up and down in a box this tall

/// Where the name of a place on a tile is written: its left edge and baseline.
/// `sprite` is what stands there, null if it has none.
SDL_Point place_name_origin(const TerrainView& view, const render::BitmapFont& font,
                            float ui_scale, world::Tile tile, const std::string& name,
                            const render::AnchoredSprite* sprite) {
    constexpr int kRise = 20;   // the box's top is this far above the tile
    constexpr int kLineH = 31;  // ascender 22 + descender 8 + 1
    const render::Vec2 p = view.screen_position(tile.x, tile.y);
    // It keeps its distance from the top of the sprite as the map zooms.
    float rise = kRise;
    if (sprite) rise -= sprite->anchor_y * (view.camera.zoom / ui_scale - 1.0f);
    return {static_cast<int>(p.x / ui_scale) - font.measure_text(name.c_str()) / 2,
            static_cast<int>(p.y / ui_scale - rise) + (kBoxH - kLineH) / 2 + font.ascender()};
}

/// Where the name of a merchant out on the map is written.
SDL_Point merchant_name_origin(const TerrainView& view, const render::BitmapFont& font,
                               float ui_scale, const sim::Merchant& merchant) {
    constexpr int kRise = 60;        // the box's top is this far above the merchant
    constexpr float kHeadRise = 30;  // about how far the merchant's head is
    const int line_h = font.ascender() + font.descender() + 1;
    const render::Vec2 p = view.screen_position(merchant.x, merchant.y);
    // It keeps its distance from the head as the map zooms.
    const float rise = kRise + kHeadRise * (view.camera.zoom / ui_scale - 1.0f);
    return {static_cast<int>(p.x / ui_scale) - font.measure_text(merchant.name.c_str()) / 2,
            static_cast<int>(p.y / ui_scale - rise) + (kBoxH - line_h) / 2 + font.ascender()};
}

}  // namespace

void MapLabels::render(const TerrainView& view, render::FontCache& fonts, float ui_scale) {
    if (places_visible_) render_places(view, fonts, ui_scale);
    if (merchants_visible_) render_merchants(view, fonts, ui_scale);
}

void MapLabels::draw(const render::BitmapFont& font, const std::string& text, SDL_Point origin,
                     SDL_Color color, SDL_Color edge) const {
    for (const int dx : {-1, 1})
        font.draw_text(renderer_, text.c_str(), origin.x + dx, origin.y, edge);
    font.draw_text(renderer_, text.c_str(), origin.x, origin.y, color);
}

void MapLabels::render_places(const TerrainView& view, render::FontCache& fonts, float ui_scale) {
    constexpr SDL_Color kWhite = {255, 255, 255, 255}, kBlack = {0, 0, 0, 255};
    const render::BitmapFont* font = fonts.get("clea", 14);
    if (!font) return;

    for (const world::PlacedBuilding& b : view.region.buildings())
        if (!b.name.empty())
            draw(*font, b.name,
                 place_name_origin(view, *font, ui_scale, {b.x, b.y}, b.name,
                                   sprites_->get(still_sprite_id(b))),
                 kWhite, kBlack);

    const auto episode = registry_->episodes().find(session_->episode_id());
    if (episode == registry_->episodes().end()) return;
    for (const world::SpecialPoint& point : view.region.special_points()) {
        const auto sign = episode->second.signs.find(point.id);
        if (sign == episode->second.signs.end()) continue;
        const auto mate = session_->world().find_signpost(sign->second.mate);
        if (!mate) continue;
        const std::string& name = session_->world().region(mate->region).name();
        draw(*font, name,
             place_name_origin(view, *font, ui_scale, world::tile_of(point.x, point.y), name,
                               sprites_->get(still_sprite_id(point))),
             kWhite, kBlack);
    }
}

// Each name is in the colour of the merchant's family. Those inside a market are
// listed beside its name.
void MapLabels::render_merchants(const TerrainView& view, render::FontCache& fonts,
                                 float ui_scale) {
    constexpr int kColumnGap = 5;  // between a market's name and its column
    // By family colour, 0 being none.
    constexpr SDL_Color kColours[] = {{192, 192, 192, 255}, {240, 208, 0, 255},
                                      {240, 64, 64, 255},   {124, 124, 253, 255},
                                      {112, 240, 240, 255}};
    constexpr int kDarkColour = 3;  // edged in grey, as black would not set it off
    constexpr SDL_Color kGrey = {64, 64, 64, 255}, kBlack = {0, 0, 0, 255};
    const render::BitmapFont* font = fonts.get("clea", 10);
    const render::BitmapFont* market_font = fonts.get("clea", 14);
    if (!font || !market_font) return;

    std::map<const sim::Market*, int> listed;  // names already in each market's column
    for (const sim::Merchant& m : session_->merchants()) {
        if (m.region != view.region_index) continue;
        const int colour = session_->colour_of(m.owner);
        if (colour < 0 || colour >= static_cast<int>(std::size(kColours))) continue;

        SDL_Point origin;
        const sim::Market* market = sim::market_of(session_->economy(), m);
        const world::PlacedBuilding* hub =
            market ? view.region.building_with_corner(market->x, market->y) : nullptr;
        if (hub) {
            origin = place_name_origin(view, *market_font, ui_scale, {hub->x, hub->y}, hub->name,
                                       sprites_->get(still_sprite_id(*hub)));
            origin.x += market_font->measure_text(hub->name.c_str()) + kColumnGap;
            origin.y += font->ascender() - market_font->ascender() +
                        listed[market]++ * ui::cell_height(*font);
        } else {
            origin = merchant_name_origin(view, *font, ui_scale, m);
        }
        draw(*font, m.name, origin, kColours[colour], colour == kDarkColour ? kGrey : kBlack);
    }
}

}  // namespace opente::gameplay
