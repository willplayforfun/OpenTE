#include "gameplay/production_windows.h"

#include <algorithm>
#include <memory>
#include <utility>

namespace opente::gameplay {

bool ProductionWindows::open(int region, int tx, int ty, SDL_Point anchor, SDL_Point canvas) {
    session_->refresh_markets();  // it may have been placed since the last tick
    for (const world::PlacedBuilding& b : session_->world().region(region).buildings()) {
        if (tx < b.x || ty < b.y || tx >= b.x + b.width || ty >= b.y + b.height) continue;
        if (!session_->workshop_at(region, b.x, b.y)) continue;
        for (const ProductionWindow* window : windows_)
            if (window->region() == region && window->tile_x() == b.x &&
                window->tile_y() == b.y)
                return true;
        auto window = std::make_unique<ProductionWindow>(*registry_, *session_, *sprites_,
                                                         *audio_, region, b.x, b.y, anchor);
        windows_.push_back(window.get());
        ui_manager_->open(std::move(window), canvas.x, canvas.y);
        return true;
    }
    return false;
}

void ProductionWindows::update() {
    for (std::size_t i = windows_.size(); i-- > 0;) {
        ProductionWindow* window = windows_[i];
        if (const char* why = window->take_refusal()) messages_->show(why);
        if (!window->close_requested()) continue;
        ui_manager_->close(window);
        windows_.erase(windows_.begin() + static_cast<std::ptrdiff_t>(i));
    }
}

bool ProductionWindows::close_top() {
    if (windows_.empty()) return false;
    ui_manager_->close(windows_.back());
    windows_.pop_back();
    return true;
}

void ProductionWindows::close_all() {
    for (ProductionWindow* window : windows_) ui_manager_->close(window);
    windows_.clear();
}

std::string ProductionWindows::hint(int x, int y) const {
    for (std::size_t i = windows_.size(); i-- > 0;) {
        std::string text = windows_[i]->hint(x, y);
        if (!text.empty()) return text;
    }
    return "";
}

bool ProductionWindows::covers(int x, int y) const {
    return std::any_of(windows_.begin(), windows_.end(),
                       [&](const ProductionWindow* w) { return w->bounds().contains(x, y); });
}

}  // namespace opente::gameplay
