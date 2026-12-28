#pragma once

#include <SDL.h>

#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "audio/audio_system.h"
#include "data/registry.h"
#include "gameplay/construction_mode.h"
#include "gameplay/message_stack.h"
#include "gameplay/side_panel.h"
#include "render/anchored_sprite.h"
#include "render/area_overlay.h"
#include "render/camera.h"
#include "render/sprite_cache.h"
#include "render/terrain_renderer.h"
#include "ui/build_menu.h"
#include "ui/manager.h"
#include "ui/skin.h"
#include "world/pathway.h"

namespace opente::sim { class GameSession; }

namespace opente::gameplay {

/// Building and path construction in the active region: the build menu, what is
/// being placed and its preview on the map. sim/construction.h carries it out.
/// The scene passes on input as tiles; everything passed to the constructor must
/// outlive this.
class ConstructionController : public SidePanel {
public:
    ConstructionController(SDL_Renderer* renderer, const data::DataRegistry& registry,
                           sim::GameSession& session, render::SpriteCache& sprites,
                           ui::UIManager& ui_manager, MessageStack& messages,
                           audio::AudioSystem& audio);

    // The menu holds callbacks to this object.
    ConstructionController(const ConstructionController&) = delete;
    ConstructionController& operator=(const ConstructionController&) = delete;

    /// Switches to another region, abandoning any construction.
    void set_region(int region_index);
    /// The one-time tips already given.
    const std::set<std::string>& shown_tips() const { return shown_tips_; }
    void set_shown_tips(std::set<std::string> tips) { shown_tips_ = std::move(tips); }

    /// Whether something is being placed. Time stands still while it is.
    bool is_active() const { return mode_.is_active(); }

    // The panel is the build menu.
    void open_panel(int canvas_w, int canvas_h) override;
    /// Also abandons any construction.
    void close_panel() override;
    bool panel_open() const override { return build_menu_ != nullptr; }
    int panel_right() const override;

    /// Developer tool: each left click puts down this resource building, unowned
    /// and free, until cancelled.
    void begin_spawn(const std::string& building_id);

    /// Abandons the construction. The menu stays open.
    void cancel();
    /// As `cancel`, and the menu no longer highlights the building or path.
    void cancel_and_deselect();

    void on_mouse_move(int tx, int ty) { mode_.on_mouse_move(tx, ty); }
    void on_left_click();
    void on_right_click();
    /// Advances the build menu's held scrollbar and lists what new advances
    /// allow. Call once a frame.
    void update(float dt) {
        if (build_menu_) build_menu_->update(dt);
        refresh_build_menu();
    }

    /// The building waiting for confirmation, if any.
    std::optional<world::PlacedBuilding> pinned_building() const;
    /// The tiles of the path being planned, up to the cursor; null if none.
    const world::PathwayPlan::Tiles* planned_tiles();
    /// Draws the overlays and path preview: over the terrain, under buildings.
    void render(const render::Camera& camera, const render::TerrainRenderer& terrain,
                SDL_Point window_size);

private:
    const world::Region& region() const;

    void load_build_menu_skin();
    ui::BuildMenuData build_menu_data() const;
    void refresh_build_menu();
    ui::BuildMenuStrings build_menu_strings() const;
    /// Shows the state of the construction on the menu.
    void sync_build_menu();

    void on_item_selected(const std::string& id);
    void start_path_plan(const std::string& path_type);
    /// Drops the plan's waypoints that `mode_` no longer has.
    void sync_path_plan();
    /// Extends a copy of the plan to the tile under the cursor.
    void update_cursor_plan();
    /// Carries out a confirmed construction, then brings plan and menu in line.
    void finish_click(const std::optional<ConstructionResult>& confirmed);
    void apply(const ConstructionResult& result);

    std::vector<render::OverlayTileSet> market_radius_overlays() const;
    std::vector<render::OverlayTileSet> building_overlays() const;
    std::vector<render::OverlayTileSet> path_overlays(const render::Camera& camera,
                                                      SDL_Point window_size);

    SDL_Renderer* renderer_;
    const data::DataRegistry* registry_;
    sim::GameSession* session_;
    render::SpriteCache* sprites_;
    ui::UIManager* ui_manager_;
    MessageStack* messages_;
    audio::AudioSystem* audio_;
    int region_index_ = 0;

    ui::ConsSkin menu_skin_;
    std::map<std::string, ui::SkinSprite> path_pictures_;  // by path type
    ui::BuildMenu* build_menu_ = nullptr;  // owned by ui_manager_
    std::set<std::string> shown_tips_;
    unsigned shown_revision_ = 0;  // of the advances the menu lists

    ConstructionMode mode_;
    bool spawning_ = false;  // `mode_` holds a building from `begin_spawn`
    std::optional<world::PathwayPlan> path_plan_;
    std::optional<world::PathwayPlan> cursor_plan_;  // for the tile below
    int cursor_plan_tx_ = -1;
    int cursor_plan_ty_ = -1;
    bool cursor_valid_ = false;  // whether a click there would be accepted

    render::AnchoredSprite path_marker_;
};

}  // namespace opente::gameplay
