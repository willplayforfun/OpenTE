#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace opente::gameplay {

enum class ConstructionPhase {
    None,
    BuildingAiming,   // footprint follows cursor; no confirm yet
    BuildingPinned,   // footprint locked; confirm button active
    TrailPlacing,     // click-by-click waypoint placement
    TrailConfirm,     // waypoints locked; confirm button active
};

struct TrailMarker {
    int tx = 0;
    int ty = 0;
};

/// What the player confirmed. Returned once per confirmation.
struct ConstructionResult {
    std::string              id;       // building id or path type
    bool                     is_path = false;
    int                      tx = 0;   // building anchor tile
    int                      ty = 0;
    std::vector<TrailMarker> waypoints;  // path only
};

/// Tracks the active construction-mode state and cursor position.
/// Purely logical — no rendering, no SDL, no registry access.
class ConstructionMode {
public:
    /// Vets a clicked path waypoint: returns the tile to record (a long
    /// stretch may stop short of the click), or nothing to refuse it.
    std::function<std::optional<TrailMarker>(int tx, int ty)> accept_waypoint;

    /// Vets the click that pins a building; false leaves it following the
    /// cursor.
    std::function<bool(int tx, int ty)> accept_building;

    /// Vets the click that completes a path; false keeps placing points.
    std::function<bool()> accept_path;

    ConstructionPhase phase()       const noexcept { return phase_; }
    const std::string& selected_id() const noexcept { return selected_id_; }
    bool is_active()                const noexcept { return phase_ != ConstructionPhase::None; }

    bool awaiting_confirm() const noexcept {
        return phase_ == ConstructionPhase::BuildingPinned ||
               phase_ == ConstructionPhase::TrailConfirm;
    }

    int cursor_tx() const noexcept { return cursor_tx_; }
    int cursor_ty() const noexcept { return cursor_ty_; }
    int pinned_tx() const noexcept { return pinned_tx_; }
    int pinned_ty() const noexcept { return pinned_ty_; }

    const std::vector<TrailMarker>& trail_markers() const noexcept { return trail_markers_; }

    // Enter building-placement mode. Phase: None → BuildingAiming.
    void enter_building(const std::string& building_id);

    // Enter trail-placement mode. Phase: None → TrailPlacing.
    void enter_trail(const std::string& path_id);

    // Update cursor tile (call on SDL_MOUSEMOTION).
    void on_mouse_move(int new_tx, int new_ty) noexcept;

    // Left click:
    //   BuildingAiming -> BuildingPinned
    //   BuildingPinned -> confirms
    //   TrailPlacing   -> adds a waypoint; on the last waypoint again -> TrailConfirm
    //   TrailConfirm   -> confirms, wherever the click is
    std::optional<ConstructionResult> on_left_click();

    // Confirm button (and the confirming clicks above). A building exits
    // construction mode; a path returns to TrailPlacing with no waypoints.
    // Empty unless awaiting_confirm().
    std::optional<ConstructionResult> confirm();

    // Right click:
    //   BuildingAiming -> None
    //   BuildingPinned -> BuildingAiming
    //   TrailPlacing   -> removes the last waypoint; with none left -> None
    //   TrailConfirm   -> nothing
    void on_right_click();

    // Hard exit (ESC or "Exit" button).
    void exit();

private:
    ConstructionPhase        phase_       = ConstructionPhase::None;
    std::string              selected_id_;
    int                      cursor_tx_   = 0;
    int                      cursor_ty_   = 0;
    int                      pinned_tx_   = 0;
    int                      pinned_ty_   = 0;
    std::vector<TrailMarker> trail_markers_;
};

}  // namespace opente::gameplay
