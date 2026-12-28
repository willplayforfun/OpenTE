#include "gameplay/signpost_windows.h"

#include <algorithm>
#include <memory>
#include <string>
#include <utility>

#include "ui/text_layout.h"

namespace opente::gameplay {

bool SignpostWindows::open(const world::Region& region, int tx, int ty, SDL_Point anchor,
                           SDL_Point canvas) {
    const auto episode = registry_->episodes().find(region.episode());
    if (episode == registry_->episodes().end()) return false;
    for (const world::SpecialPoint& point : region.special_points()) {
        if (static_cast<int>(point.x) != tx || static_cast<int>(point.y) != ty) continue;
        for (const SignpostWindow* window : windows_)
            if (window->content().sign_id == point.id) return true;

        const auto sign = episode->second.signs.find(point.id);
        if (sign == episode->second.signs.end()) return false;
        const auto mate = world_->find_signpost(sign->second.mate);
        if (!mate) return false;
        const std::string& destination = world_->region(mate->region).name();
        const auto type = registry_->buildings().find(region.culture_set() + "." + point.kind);

        SignpostWindow::Content content;
        content.sign_id = point.id;
        content.mate_id = sign->second.mate;
        content.title = sign->second.name;
        content.desc = registry_->text("sign.labl.desc");
        ui::replace_token(content.desc, "[1:signpost type]",
                      type != registry_->buildings().end() ? type->second.name : "");
        ui::replace_token(content.desc, "[2:region name]", region.name());
        ui::replace_token(content.desc, "[3:region name]", destination);
        content.combat = registry_->text("sign.labl.disa");  // there is no combat yet
        content.button = registry_->text("sign.labl.swit");
        ui::replace_token(content.button, "[1:region name]", destination);

        auto window = std::make_unique<SignpostWindow>(*sprites_, *audio_, std::move(content),
                                                       anchor);
        windows_.push_back(window.get());
        ui_manager_->open(std::move(window), canvas.x, canvas.y);
        return true;
    }
    return false;
}

void SignpostWindows::update() {
    for (std::size_t i = windows_.size(); i-- > 0;) {
        SignpostWindow* window = windows_[i];
        if (!window->close_requested()) continue;
        const bool travel = window->switch_requested();
        const std::string mate_id = window->content().mate_id;
        ui_manager_->close(window);
        windows_.erase(windows_.begin() + static_cast<std::ptrdiff_t>(i));
        if (!travel) continue;
        if (const auto mate = world_->find_signpost(mate_id)) {
            on_travel(mate->region, static_cast<int>(mate->point->x),
                      static_cast<int>(mate->point->y));
            return;  // travelling can close the other windows
        }
    }
}

bool SignpostWindows::close_top() {
    if (windows_.empty()) return false;
    ui_manager_->close(windows_.back());
    windows_.pop_back();
    return true;
}

void SignpostWindows::close_all() {
    for (SignpostWindow* window : windows_) ui_manager_->close(window);
    windows_.clear();
}

bool SignpostWindows::covers(int x, int y) const {
    return std::any_of(windows_.begin(), windows_.end(),
                       [&](const SignpostWindow* w) { return w->bounds().contains(x, y); });
}

}  // namespace opente::gameplay
