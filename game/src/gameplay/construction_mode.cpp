#include "gameplay/construction_mode.h"

namespace opente::gameplay {

void ConstructionMode::enter_building(const std::string& building_id) {
    selected_id_   = building_id;
    trail_markers_.clear();
    phase_         = ConstructionPhase::BuildingAiming;
}

void ConstructionMode::enter_trail(const std::string& path_id) {
    selected_id_   = path_id;
    trail_markers_.clear();
    phase_         = ConstructionPhase::TrailPlacing;
}

void ConstructionMode::on_mouse_move(int new_tx, int new_ty) noexcept {
    cursor_tx_ = new_tx;
    cursor_ty_ = new_ty;
}

std::optional<ConstructionResult> ConstructionMode::on_left_click() {
    const bool on_last_marker = !trail_markers_.empty() &&
                                trail_markers_.back().tx == cursor_tx_ &&
                                trail_markers_.back().ty == cursor_ty_;
    switch (phase_) {
        case ConstructionPhase::BuildingAiming:
            if (accept_building && !accept_building(cursor_tx_, cursor_ty_)) break;
            pinned_tx_ = cursor_tx_;
            pinned_ty_ = cursor_ty_;
            phase_     = ConstructionPhase::BuildingPinned;
            break;
        case ConstructionPhase::BuildingPinned:
            return confirm();
        case ConstructionPhase::TrailPlacing:
            if (!on_last_marker) {
                if (!accept_waypoint)
                    trail_markers_.push_back({cursor_tx_, cursor_ty_});
                else if (const auto marker = accept_waypoint(cursor_tx_, cursor_ty_))
                    trail_markers_.push_back(*marker);
            } else if (trail_markers_.size() > 1 && (!accept_path || accept_path()))
                phase_ = ConstructionPhase::TrailConfirm;
            break;
        case ConstructionPhase::TrailConfirm:
            return confirm();  // a click anywhere confirms
        default:
            break;
    }
    return std::nullopt;
}

std::optional<ConstructionResult> ConstructionMode::confirm() {
    if (!awaiting_confirm()) return std::nullopt;
    ConstructionResult result{selected_id_,
                              phase_ == ConstructionPhase::TrailConfirm,
                              pinned_tx_, pinned_ty_, trail_markers_};
    if (result.is_path) {
        // Stay in build mode, ready for the next path of the same type.
        trail_markers_.clear();
        phase_ = ConstructionPhase::TrailPlacing;
    } else {
        exit();
    }
    return result;
}

void ConstructionMode::on_right_click() {
    switch (phase_) {
        case ConstructionPhase::BuildingAiming:
            exit();
            break;
        case ConstructionPhase::BuildingPinned:
            phase_ = ConstructionPhase::BuildingAiming;
            break;
        case ConstructionPhase::TrailPlacing:
            if (trail_markers_.empty())
                exit();
            else
                trail_markers_.pop_back();
            break;
        default:
            break;
    }
}

void ConstructionMode::exit() {
    phase_ = ConstructionPhase::None;
    selected_id_.clear();
    trail_markers_.clear();
}

}  // namespace opente::gameplay
