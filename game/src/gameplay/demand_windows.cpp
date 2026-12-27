#include "gameplay/demand_windows.h"

#include <algorithm>
#include <memory>
#include <utility>

namespace opente::gameplay {

bool DemandWindows::open(int region, int tx, int ty, SDL_Point anchor, SDL_Point canvas) {
    session_->refresh_markets();  // it may have been placed since the last tick
    for (const world::PlacedBuilding& b : session_->world().region(region).buildings()) {
        if (tx < b.x || ty < b.y || tx >= b.x + b.width || ty >= b.y + b.height) continue;
        const auto type = registry_->buildings().find(b.id);
        if (type == registry_->buildings().end() || type->second.type != "bdem") continue;
        // Bridges are of this kind but have no window.
        if (b.id.substr(b.id.find('.') + 1) == "brid") continue;
        for (const DemandWindow* window : windows_)
            if (window->region() == region && window->tile_x() == b.x &&
                window->tile_y() == b.y)
                return true;
        auto window = std::make_unique<DemandWindow>(*registry_, *session_, *sprites_,
                                                     *audio_, region, b.x, b.y, anchor);
        windows_.push_back(window.get());
        ui_manager_->open(std::move(window), canvas.x, canvas.y);
        return true;
    }
    return false;
}

void DemandWindows::update(float dt) {
    for (std::size_t i = windows_.size(); i-- > 0;) {
        DemandWindow* window = windows_[i];
        if (window->close_requested()) {
            ui_manager_->close(window);
            windows_.erase(windows_.begin() + static_cast<std::ptrdiff_t>(i));
            continue;
        }
        window->update(dt);
    }
}

bool DemandWindows::close_top() {
    if (windows_.empty()) return false;
    ui_manager_->close(windows_.back());
    windows_.pop_back();
    return true;
}

void DemandWindows::close_all() {
    for (DemandWindow* window : windows_) ui_manager_->close(window);
    windows_.clear();
}

std::string DemandWindows::hint(int x, int y) const {
    for (std::size_t i = windows_.size(); i-- > 0;) {
        std::string text = windows_[i]->hint(x, y);
        if (!text.empty()) return text;
    }
    return "";
}

bool DemandWindows::covers(int x, int y) const {
    return std::any_of(windows_.begin(), windows_.end(),
                       [&](const DemandWindow* w) { return w->bounds().contains(x, y); });
}

}  // namespace opente::gameplay
