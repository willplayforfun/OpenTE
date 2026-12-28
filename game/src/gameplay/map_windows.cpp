#include "gameplay/map_windows.h"

#include <algorithm>
#include <optional>
#include <utility>

#include "gameplay/demand_window.h"
#include "gameplay/market_window.h"
#include "gameplay/production_window.h"
#include "gameplay/resource_window.h"
#include "gameplay/signpost_window.h"

namespace opente::gameplay {

namespace {

const world::PlacedBuilding* building_on(const world::Region& region, int tx, int ty) {
    for (const world::PlacedBuilding& b : region.buildings())
        if (ui::Rect{b.x, b.y, b.width, b.height}.contains(tx, ty)) return &b;
    return nullptr;
}

/// The window for a kind of building; null if it has none.
std::unique_ptr<MapWindow> window_for(const MapWindow::Context& context,
                                      const world::PlacedBuilding& building,
                                      const MapWindow::Place& place, SDL_Point anchor) {
    if (building.radius != 0) return std::make_unique<MarketWindow>(context, place, anchor);
    const auto type = context.registry.buildings().find(building.id);
    if (type == context.registry.buildings().end()) return nullptr;
    const std::string& kind = type->second.type;
    if (kind == "bres") return std::make_unique<ResourceWindow>(context, place, anchor);
    if (kind == "bpro") return std::make_unique<ProductionWindow>(context, place, anchor);
    // Bridges are demand buildings too, but have no window.
    if (kind == "bdem" && !building.id.ends_with(".brid"))
        return std::make_unique<DemandWindow>(context, place, anchor);
    return nullptr;
}

}  // namespace

bool MapWindows::is_open(const MapWindow::Place& place) const {
    return std::any_of(windows_.begin(), windows_.end(),
                       [&](const MapWindow* w) { return w->place() == place; });
}

void MapWindows::show(std::unique_ptr<MapWindow> window, SDL_Point canvas) {
    windows_.push_back(window.get());
    ui_manager_->open(std::move(window), canvas.x, canvas.y);
}

bool MapWindows::open_building(int region, int tx, int ty, SDL_Point anchor, SDL_Point canvas) {
    context_.session.refresh_markets();  // it may have been built since the last tick
    const world::PlacedBuilding* building =
        building_on(context_.session.world().region(region), tx, ty);
    if (!building) return false;
    const MapWindow::Place place{region, building->x, building->y};
    if (is_open(place)) return true;
    std::unique_ptr<MapWindow> window = window_for(context_, *building, place, anchor);
    if (!window) return false;
    show(std::move(window), canvas);
    return true;
}

bool MapWindows::open_market(int region, int tx, int ty, SDL_Point anchor, SDL_Point canvas) {
    const world::PlacedBuilding* building =
        building_on(context_.session.world().region(region), tx, ty);
    return building && building->radius != 0 && open_building(region, tx, ty, anchor, canvas);
}

bool MapWindows::open_signpost(int region, int tx, int ty, SDL_Point anchor, SDL_Point canvas) {
    for (const world::SpecialPoint& sign :
         context_.session.world().region(region).special_points()) {
        if (static_cast<int>(sign.x) != tx || static_cast<int>(sign.y) != ty) continue;
        const MapWindow::Place place{region, tx, ty};
        if (is_open(place)) return true;
        std::optional<SignpostWindow::Content> content =
            SignpostWindow::describe(context_, region, sign);
        if (!content) return false;
        auto window =
            std::make_unique<SignpostWindow>(context_, place, anchor, std::move(*content));
        window->on_travel = on_travel;
        show(std::move(window), canvas);
        return true;
    }
    return false;
}

void MapWindows::update(float dt) {
    for (std::size_t i = windows_.size(); i-- > 0;) {
        MapWindow* window = windows_[i];
        if (window->close_requested()) {
            ui_manager_->close(window);
            windows_.erase(windows_.begin() + static_cast<std::ptrdiff_t>(i));
            continue;
        }
        window->update(dt);
    }
}

bool MapWindows::close_top() {
    if (windows_.empty()) return false;
    ui_manager_->close(windows_.back());
    windows_.pop_back();
    return true;
}

void MapWindows::close_all() {
    for (MapWindow* window : windows_) ui_manager_->close(window);
    windows_.clear();
}

std::string MapWindows::hint(int x, int y) const {
    for (std::size_t i = windows_.size(); i-- > 0;) {
        std::string text = windows_[i]->hint(x, y);
        if (!text.empty()) return text;
    }
    return "";
}

bool MapWindows::covers(int x, int y) const {
    return std::any_of(windows_.begin(), windows_.end(),
                       [&](const MapWindow* w) { return w->bounds().contains(x, y); });
}

}  // namespace opente::gameplay
