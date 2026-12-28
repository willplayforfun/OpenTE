#pragma once

#include <SDL.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "gameplay/map_window.h"
#include "ui/manager.h"

namespace opente::gameplay {

/// The open windows over the map: markets, farms and mines, workshops, demand
/// buildings and signposts, at most one for each.
///
/// The `open_` functions open the window of what stands on a tile, centred on
/// `anchor` on a UI canvas of size `canvas`. They return false if nothing there
/// has one, and true if its window was open already.
class MapWindows {
public:
    MapWindows(const MapWindow::Context& context, ui::UIManager& ui_manager)
        : context_(context), ui_manager_(&ui_manager) {}

    /// Called when the player asks to go to a signpost's counterpart, with the
    /// region it is in and its tile.
    std::function<void(int region, int tx, int ty)> on_travel;

    bool open_building(int region, int tx, int ty, SDL_Point anchor, SDL_Point canvas);
    /// As `open_building`, for a market only.
    bool open_market(int region, int tx, int ty, SDL_Point anchor, SDL_Point canvas);
    bool open_signpost(int region, int tx, int ty, SDL_Point anchor, SDL_Point canvas);

    /// Closes the windows that are done with. Call once a frame.
    void update(float dt);
    /// Closes the most recently opened one; false if there is none.
    bool close_top();
    void close_all();

    const std::vector<MapWindow*>& windows() const { return windows_; }
    /// The hint of the newest window that has one at a point, "" if none does.
    std::string hint(int x, int y) const;
    /// Whether a point is on any of the windows.
    bool covers(int x, int y) const;

private:
    bool is_open(const MapWindow::Place& place) const;
    void show(std::unique_ptr<MapWindow> window, SDL_Point canvas);

    MapWindow::Context context_;
    ui::UIManager* ui_manager_;
    std::vector<MapWindow*> windows_;  // oldest first; owned by ui_manager_
};

}  // namespace opente::gameplay
