#include "gameplay/region_map_view.h"

#include <algorithm>
#include <cmath>

#include "render/iso.h"

namespace opente::gameplay {
namespace {

struct Rgb {
    int r, g, b;
};

constexpr SDL_Color kWhite      = {255, 255, 255, 255};
constexpr SDL_Color kTitleColor = {252, 193, 66, 255};
constexpr SDL_Color kLabelColor = {134, 185, 140, 255};

constexpr Rgb kSignpostColor = {252, 255, 5};

/// Flat ground colour of each terrain page (`terr` low nibble).
constexpr Rgb kPageColors[16] = {
    {0, 0, 0},       {138, 179, 185}, {162, 202, 209}, {165, 113, 57},
    {57, 113, 57},   {57, 113, 57},   {57, 113, 57},   {165, 113, 57},
    {165, 113, 57},  {122, 131, 120}, {122, 131, 120}, {113, 165, 100},
    {193, 168, 71},  {193, 168, 71},  {0, 0, 0},       {0, 0, 0},
};

/// Network colours at alti 0 and alti 256.
struct Ramp {
    Rgb low, high;
};
constexpr Ramp kTrail = {{91, 105, 91}, {221, 221, 221}};
constexpr Ramp kRoad  = {{77, 89, 77}, {192, 192, 192}};
constexpr Ramp kRail  = {{48, 60, 48}, {204, 204, 204}};
constexpr Ramp kCanal = {{165, 203, 214}, {204, 204, 204}};

// Size of the view the background art was drawn for.
constexpr int kViewW = 1024;
constexpr int kViewH = 694;

constexpr int kKeyWidth     = 226;
constexpr int kKeyHeader    = 45;
constexpr int kKeyListTop   = 59;
constexpr int kKeyRowHeight = 19;
constexpr int kKeyBottom    = 15;

struct KeyKind {
    const char* label_key;
    const char* fallback;
    const char* type_a;
    const char* type_b;  // second building type listed, or nullptr
};
constexpr KeyKind kKeys[4] = {
    {"mapk.labl.dema", "Demand", "bdem", nullptr},         // top left
    {"mapk.labl.reso", "Resource", "bres", nullptr},       // bottom left
    {"mapk.labl.prod", "Production", "bpro", nullptr},     // top right
    {"mapk.labl.depo", "Depot", "bdep", "mark"},           // bottom right
};
constexpr int kProductionKey = 2;

// The group and minimise buttons are children of the title box at (8, 13).
constexpr int kTitleX  = 8;
constexpr int kTitleY  = 13;
constexpr int kGroupX  = kTitleX + 5;
constexpr int kMiniX   = kTitleX + 177;
constexpr int kButtonY = kTitleY;

Rgb lerp(Rgb a, Rgb b, int alti) {
    return {a.r + (b.r - a.r) * alti / 256, a.g + (b.g - a.g) * alti / 256,
            a.b + (b.b - a.b) * alti / 256};
}

SDL_Color opaque(Rgb c) {
    return {static_cast<Uint8>(c.r), static_cast<Uint8>(c.g), static_cast<Uint8>(c.b), 255};
}

/// Ground colour at a grid vertex: green and brown ground pales with height.
Rgb ground_color(const world::Region& region, int col, int row) {
    const int x = std::min(col, region.width() - 1);
    const int y = std::min(row, region.height() - 1);
    const int page = region.terr_at(x, y) & 0x0f;
    const Rgb base = kPageColors[page];
    if (page >= 3 && page <= 8) return lerp(base, {255, 255, 255}, region.height_at(x, y));
    return base;
}

bool on_mini_button(const ui::Rect& panel, int x, int y) {
    return ui::Rect{panel.x + kMiniX, panel.y + kButtonY, 28, 27}.contains(x, y);
}

}  // namespace

void RegionMapView::reset() {
    hidden_.clear();
    collapsed_ = false;
    labels_visible_ = true;
}

ui::Rect RegionMapView::frame(const ui::Rect& area) {
    const float scale = std::min(static_cast<float>(area.w) / kViewW,
                                 static_cast<float>(area.h) / kViewH);
    const int w = static_cast<int>(std::lround(kViewW * scale));
    const int h = static_cast<int>(std::lround(kViewH * scale));
    return {area.x + (area.w - w) / 2, area.y + (area.h - h) / 2, w, h};
}

RegionMapView::Projection RegionMapView::projection(const world::Region& region,
                                                    const ui::Rect& area) {
    const float w = static_cast<float>(region.width());
    const float h = static_cast<float>(region.height());
    const float world_w = (w + h) * render::kTileWidth / 2.0f;
    const float world_h = (w + h) * render::kTileHeight / 2.0f;
    const ui::Rect view = frame(area);
    Projection p;
    // The original fits the map to the view's width. Sizing it to the frame
    // keeps it in step with the background's diamond on other canvas shapes.
    p.zoom = std::min(view.w / world_w, view.h / world_h);
    // World x spans -h*32 .. +w*32; the map is centred in the view.
    p.x = view.x + view.w / 2.0f - (w - h) * render::kTileWidth / 4.0f * p.zoom;
    p.y = view.y + (view.h - world_h * p.zoom) / 2.0f;
    return p;
}

void RegionMapView::render(SDL_Renderer* renderer, render::FontCache& fonts,
                           const world::World& world, int region_index,
                           const render::TerrainRenderer& terrain, const ui::Rect& area) {
    const world::Region& region = world.region(region_index);
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);
    const SDL_Rect view = frame(area).to_sdl();
    if (const render::Texture* back = sprites_->get("ui.a_ui.regi"))
        SDL_RenderCopy(renderer, back->handle(), nullptr, &view);
    render_map(renderer, region, terrain, area);
    if (labels_visible_) render_labels(renderer, fonts, world, region_index, terrain, area);
    render_keys(renderer, fonts, region, area);
}

void RegionMapView::render_map(SDL_Renderer* renderer, const world::Region& region,
                               const render::TerrainRenderer& terrain,
                               const ui::Rect& area) const {
    const int w = region.width();
    const int h = region.height();

    // Tiles painted one colour: buildings over signposts over networks.
    std::vector<std::optional<SDL_Color>> paint(static_cast<std::size_t>(w) * h);
    const auto set = [&](int x, int y, SDL_Color color) {
        if (x >= 0 && y >= 0 && x < w && y < h) paint[static_cast<std::size_t>(y) * w + x] = color;
    };
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const world::TileConnectivity& c = region.connectivity_at(x, y);
            const Ramp* ramp = c.canal ? &kCanal : c.rail ? &kRail
                             : c.road ? &kRoad : c.trail ? &kTrail : nullptr;
            if (ramp) set(x, y, opaque(lerp(ramp->low, ramp->high, region.height_at(x, y))));
        }
    }
    for (const world::SpecialPoint& p : region.special_points())
        set(static_cast<int>(p.x), static_cast<int>(p.y), opaque(kSignpostColor));
    const std::array<int, 3> unused = registry_->map_color("unse");
    for (const world::PlacedBuilding& b : region.buildings()) {
        const auto it = registry_->buildings().find(b.id);
        if (it == registry_->buildings().end()) continue;
        const std::array<int, 3>& rgb = hidden_.count(b.id) ? unused : it->second.color;
        for (int y = b.y; y < b.y + b.height; ++y)
            for (int x = b.x; x < b.x + b.width; ++x)
                set(x, y, opaque({rgb[0], rgb[1], rgb[2]}));
    }

    const Projection p = projection(region, area);
    const auto position = [&](int col, int row) {
        const render::Vec2 v = render::tile_to_world(static_cast<float>(col),
                                                     static_cast<float>(row));
        const float lift = terrain.sample_height(col, row) * render::kPixelsPerAltiUnit;
        return SDL_FPoint{p.x + v.x * p.zoom, p.y + (v.y - lift) * p.zoom};
    };

    std::vector<SDL_Vertex> vertices;
    std::vector<int> indices;
    vertices.reserve(static_cast<std::size_t>(w) * h * 4);
    indices.reserve(static_cast<std::size_t>(w) * h * 6);
    constexpr int kCorner[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const auto& flat = paint[static_cast<std::size_t>(y) * w + x];
            const int first = static_cast<int>(vertices.size());
            for (const auto& corner : kCorner) {
                const int col = x + corner[0];
                const int row = y + corner[1];
                const SDL_Color color = flat ? *flat : opaque(ground_color(region, col, row));
                vertices.push_back({position(col, row), color, {0.0f, 0.0f}});
            }
            for (const int i : {0, 1, 2, 0, 2, 3}) indices.push_back(first + i);
        }
    }
    SDL_RenderGeometry(renderer, nullptr, vertices.data(), static_cast<int>(vertices.size()),
                       indices.data(), static_cast<int>(indices.size()));
}

/// Signposts are labelled with the region they lead to. The original also
/// labels each market with its name, which OpenTE's markets don't have yet.
void RegionMapView::render_labels(SDL_Renderer* renderer, render::FontCache& fonts,
                                  const world::World& world, int region_index,
                                  const render::TerrainRenderer& terrain,
                                  const ui::Rect& area) const {
    const world::Region& region = world.region(region_index);
    const auto episode = registry_->episodes().find(region.episode());
    if (episode == registry_->episodes().end()) return;
    const Projection p = projection(region, area);
    for (const world::SpecialPoint& sign : region.special_points()) {
        const auto entry = episode->second.signs.find(sign.id);
        if (entry == episode->second.signs.end()) continue;
        std::string target;
        for (int i = 0; i < world.region_count() && target.empty(); ++i)
            for (const world::SpecialPoint& other : world.region(i).special_points())
                if (other.id == entry->second.mate) target = world.region(i).name();
        if (target.empty()) continue;

        const int col = static_cast<int>(sign.x);
        const int row = static_cast<int>(sign.y);
        const render::Vec2 v = render::tile_to_world(static_cast<float>(col),
                                                     static_cast<float>(row));
        const float lift = terrain.sample_height(col, row) * render::kPixelsPerAltiUnit;
        const int x = static_cast<int>(std::lround(p.x + v.x * p.zoom));
        const int y = static_cast<int>(std::lround(p.y + (v.y - lift) * p.zoom));
        // The label is a child of the map view, so the view's own offset is
        // added again to the projected screen position.
        draw_line(renderer, fonts.get("clea", 8), target,
                  {x - 116, y - 40 + area.y, 233, 25}, kLabelColor, true, 1);
    }
}

SDL_Point RegionMapView::position_of(const world::Region& region,
                                     const render::TerrainRenderer& terrain,
                                     const ui::Rect& area, int col, int row) const {
    const Projection p = projection(region, area);
    const render::Vec2 v = render::tile_to_world(static_cast<float>(col),
                                                 static_cast<float>(row));
    const float lift = terrain.sample_height(col, row) * render::kPixelsPerAltiUnit;
    return {static_cast<int>(std::lround(p.x + v.x * p.zoom)),
            static_cast<int>(std::lround(p.y + (v.y - lift) * p.zoom))};
}

std::vector<RegionMapView::Key> RegionMapView::layout_keys(const world::Region& region,
                                                           const ui::Rect& area) const {
    std::vector<Key> keys;
    for (int corner = 0; corner < 4; ++corner) {
        // Collapsed, only the Production key's header stays on screen.
        if (collapsed_ && corner != kProductionKey) continue;
        Key key;
        key.corner = corner;
        const KeyKind& kind = kKeys[corner];
        if (!collapsed_) {
            // Types present in the region, in the order first met.
            for (const world::PlacedBuilding& b : region.buildings()) {
                const auto it = registry_->buildings().find(b.id);
                if (it == registry_->buildings().end()) continue;
                const std::string& type = it->second.type;
                if (type != kind.type_a && !(kind.type_b && type == kind.type_b)) continue;
                const auto row = std::find_if(key.rows.begin(), key.rows.end(),
                                              [&](const Row& r) { return r.id == b.id; });
                if (row != key.rows.end()) ++row->count;
                else key.rows.push_back({b.id, it->second.name, 1});
            }
        }
        const int height = collapsed_
            ? kKeyHeader
            : kKeyListTop + static_cast<int>(key.rows.size()) * kKeyRowHeight + kKeyBottom;
        const bool right = corner >= 2;
        const bool bottom = corner % 2 == 1;
        key.panel = {right ? area.x + area.w - kKeyWidth : area.x,
                     bottom ? area.y + area.h - height : area.y, kKeyWidth, height};
        keys.push_back(std::move(key));
    }
    return keys;
}

void RegionMapView::render_keys(SDL_Renderer* renderer, render::FontCache& fonts,
                                const world::Region& region, const ui::Rect& area) const {
    const render::Texture* back = sprites_->get("ui.a_ui.mapk.back");
    const render::Texture* bottom = sprites_->get("ui.a_ui.mapk.bott");
    const render::Texture* group = sprites_->get("ui.a_ui.stdc.mbut");
    const render::Texture* mini = sprites_->get("ui.a_ui.stdc.mini");
    const std::array<int, 3> unused = registry_->map_color("unse");

    for (const Key& key : layout_keys(region, area)) {
        const ui::Rect& panel = key.panel;
        if (back) {
            const int h = std::min(collapsed_ ? panel.h : panel.h - kKeyBottom, back->height());
            const SDL_Rect src = {0, 0, kKeyWidth, h};
            const SDL_Rect dst = {panel.x, panel.y, kKeyWidth, h};
            SDL_RenderCopy(renderer, back->handle(), &src, &dst);
        }
        if (bottom && !collapsed_) {
            const SDL_Rect dst = {panel.x, panel.y + panel.h - kKeyBottom, kKeyWidth, kKeyBottom};
            SDL_RenderCopy(renderer, bottom->handle(), nullptr, &dst);
        }
        if (group) {  // two frames; the first is the button at rest
            const SDL_Rect src = {0, 0, 24, 24};
            const SDL_Rect dst = {panel.x + kGroupX, panel.y + kButtonY, 24, 24};
            SDL_RenderCopy(renderer, group->handle(), &src, &dst);
        }
        if (mini && key.corner == kProductionKey) {
            const SDL_Rect src = {0, 0, 28, 27};
            const SDL_Rect dst = {panel.x + kMiniX, panel.y + kButtonY, 28, 27};
            SDL_RenderCopy(renderer, mini->handle(), &src, &dst);
        }
        const KeyKind& kind = kKeys[key.corner];
        draw_line(renderer, fonts.get("seri", 11),
                  registry_->text(kind.label_key, kind.fallback),
                  {panel.x + kTitleX, panel.y + kTitleY, 209, 20}, kTitleColor, true, 1);

        int y = panel.y + kKeyListTop;
        for (const Row& row : key.rows) {
            const auto it = registry_->buildings().find(row.id);
            const std::array<int, 3>& rgb = hidden_.count(row.id) ? unused : it->second.color;
            const SDL_Rect swatch = {panel.x + 16 + 8, y, 17, 17};
            SDL_SetRenderDrawColor(renderer, static_cast<Uint8>(rgb[0]),
                                   static_cast<Uint8>(rgb[1]), static_cast<Uint8>(rgb[2]), 255);
            SDL_RenderFillRect(renderer, &swatch);
            draw_line(renderer, fonts.get("sans", 8),
                      row.name + " (" + std::to_string(row.count) + ")",
                      {panel.x + 16 + 30, y, 163, 17}, kWhite, false, 1);
            y += kKeyRowHeight;
        }
    }
}

std::set<std::string> RegionMapView::listed_ids(const world::Region& region) const {
    std::set<std::string> ids;
    for (const world::PlacedBuilding& b : region.buildings()) {
        const auto it = registry_->buildings().find(b.id);
        if (it == registry_->buildings().end()) continue;
        for (const KeyKind& kind : kKeys)
            if (it->second.type == kind.type_a || (kind.type_b && it->second.type == kind.type_b))
                ids.insert(b.id);
    }
    return ids;
}

/// Shows only `shown`; if that is already the case, shows everything again.
void RegionMapView::focus(const world::Region& region, const std::set<std::string>& shown) {
    std::set<std::string> others;
    for (const std::string& id : listed_ids(region))
        if (!shown.count(id)) others.insert(id);
    if (hidden_ == others) hidden_.clear();
    else hidden_ = std::move(others);
}

bool RegionMapView::click_keys(const world::Region& region, const ui::Rect& area,
                               int x, int y, bool right_button) {
    const auto toggle = [this](const std::string& id) {
        if (!hidden_.erase(id)) hidden_.insert(id);
    };
    for (const Key& key : layout_keys(region, area)) {
        if (!key.panel.contains(x, y)) continue;
        if (key.corner == kProductionKey && on_mini_button(key.panel, x, y)) {
            if (!right_button) collapsed_ = !collapsed_;
        } else if (y < key.panel.y + kKeyHeader) {
            std::set<std::string> group;
            const KeyKind& kind = kKeys[key.corner];
            for (const std::string& id : listed_ids(region)) {
                const std::string& type = registry_->buildings().at(id).type;
                if (type == kind.type_a || (kind.type_b && type == kind.type_b)) group.insert(id);
            }
            if (right_button) for (const std::string& id : group) toggle(id);
            else focus(region, group);
        } else {
            const int offset = y - (key.panel.y + kKeyListTop);
            const int i = offset / kKeyRowHeight;
            if (offset >= 0 && i < static_cast<int>(key.rows.size())) {
                if (right_button) toggle(key.rows[static_cast<std::size_t>(i)].id);
                else focus(region, {key.rows[static_cast<std::size_t>(i)].id});
            }
        }
        return true;
    }
    return false;
}

std::string RegionMapView::hint(const world::Region& region, const ui::Rect& area,
                                int x, int y) const {
    for (const Key& key : layout_keys(region, area)) {
        if (!key.panel.contains(x, y)) continue;
        if (key.corner == kProductionKey && on_mini_button(key.panel, x, y))
            return registry_->text("mapk.hint.clos");
        if (y < key.panel.y + kKeyHeader)
            return registry_->text("mapk.hint.cat1") + "\n" + registry_->text("mapk.hint.cat2");
        const int offset = y - (key.panel.y + kKeyListTop);
        if (offset >= 0 && offset / kKeyRowHeight < static_cast<int>(key.rows.size()))
            return registry_->text("mapk.hint.ite1") + "\n" + registry_->text("mapk.hint.ite2");
        return "";
    }
    return "";
}

std::optional<RegionMapView::Tile> RegionMapView::tile_at(
        const world::Region& region, const render::TerrainRenderer& terrain,
        const ui::Rect& area, int x, int y) const {
    if (!area.contains(x, y)) return std::nullopt;
    const Projection p = projection(region, area);
    const float wx = (x - p.x) / p.zoom;
    const float wy = (y - p.y) / p.zoom;
    // Flat pick, then allow for the height the surface was raised by.
    render::Vec2 tile = render::world_to_tile(wx, wy);
    for (int i = 0; i < 3; ++i) {
        const float lift = terrain.sample_height(tile.x, tile.y) * render::kPixelsPerAltiUnit;
        tile = render::world_to_tile(wx, wy + lift);
    }
    const int tx = static_cast<int>(std::floor(tile.x));
    const int ty = static_cast<int>(std::floor(tile.y));
    if (tx < 0 || ty < 0 || tx >= region.width() || ty >= region.height()) return std::nullopt;
    return Tile{tx, ty};
}

}  // namespace opente::gameplay
