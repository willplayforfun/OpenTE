#pragma once

#include <SDL.h>

#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "world/pathway.h"
#include "core/scene.h"
#include "data/registry.h"
#include "gameplay/construction_mode.h"
#include "gameplay/episode_map_view.h"
#include "gameplay/region_map_view.h"
#include "gameplay/signpost_window.h"
#include "render/area_overlay.h"
#include "render/camera.h"
#include "render/terrain_renderer.h"
#include "render/terrain_tileset.h"
#include "render/texture.h"
#include "ui/build_menu.h"
#include "ui/manager.h"
#include "ui/skin.h"
#include "world/world.h"

namespace opente::ui { class HudBars; }
namespace opente::sim { class GameSession; }

namespace opente::gameplay {

/// The main in-game view: isometric map, camera pan/zoom, build menu, and
/// dev-overlay tools. The game itself lives in the GameSession it is given;
/// this owns only what is needed to show and drive it (terrain, sprites,
/// camera, UIManager). App keeps it alive while the main menu is up.
class GameplayScene : public core::Scene {
public:
    GameplayScene(SDL_Window* window,
                  SDL_Renderer* renderer,
                  const data::DataRegistry& registry,
                  sim::GameSession& session);

    ~GameplayScene();

    bool handle_event(const SDL_Event& event) override;
    void update(float dt) override;
    void render() override;
    bool wants_quit()      const override { return wants_quit_; }
    bool wants_main_menu() const override { return wants_main_menu_; }
    /// Call on leaving for the main menu, so the game can be resumed.
    void suspend();
    /// The episode the dev GUI asked to start, or empty.
    std::string take_dev_episode() { return std::exchange(dev_episode_, {}); }

private:
    struct AnchoredSprite {
        render::Texture texture;
        float anchor_x = 0.0f;
        float anchor_y = 0.0f;
    };

    /// The three views of the world (the original's keys 1, 2 and 3).
    enum class View { Terrain, Region, Episode };

    void build_world_views();
    /// Shows the session's date, speed and treasury on the HUD.
    void update_hud_state();
    void set_view(View view);
    /// Input while the Region Map or Episode Map is up.
    bool handle_map_view_event(const SDL_Event& event, const SDL_Event& ui_event);
    /// The part of the UI canvas the Region Map fills, between the HUD bars.
    ui::Rect region_map_area() const;
    /// Centres the terrain view's camera on a tile.
    void center_on(int tx, int ty);
    void activate_region(int index);
    render::TerrainRenderer* active_terrain_renderer() const;
    void load_sprites();
    void render_decorations();
    void render_bridges();
    void render_buildings();
    /// The destination region's name over each signpost.
    void render_signpost_labels();
    /// Name of the region holding the signpost `id`; empty if there is none.
    std::string signpost_region_name(const std::string& id) const;
    bool signpost_labels_ = true;  // Shift-S
    const AnchoredSprite* building_sprite(const std::string& building_id);
    /// `offset` is in map pixels from the tile's anchor point.
    void draw_anchored(const AnchoredSprite& sprite, int tx, int ty,
                       SDL_Point offset = {0, 0}) const;
    /// The ownership flags of a headquarters or workshop.
    void render_flags(const world::PlacedBuilding& building);
    /// Opens the window of the signpost on tile (tx, ty), if there is one and it
    /// has none open. `anchor` is its place on the UI canvas.
    bool open_signpost_window(int tx, int ty, SDL_Point anchor);
    /// Right click in the terrain view, at a screen position.
    bool open_signpost_window_at(int screen_x, int screen_y);
    /// Carries out what the signpost windows' buttons asked for.
    void sweep_signpost_windows();
    void close_signpost_windows();
    /// Closes the most recently opened one; false if there is none.
    bool close_top_signpost_window();
    void build(const std::string& building_id, int tx, int ty);
    void set_money(int money);
    /// Shows the original's `uist.mess.<code>` text.
    void show_message(const char* code, const char* icon = "uerr");
    struct Message {
        std::string text;
        std::string icon;  // d_ui/bcmi leaf
        float seconds_left;
    };
    struct MessageLayout {
        int y = 0;
        std::vector<std::string> lines;
    };
    int message_left() const;
    std::vector<MessageLayout> layout_messages();
    void render_messages();
    bool click_message(int x, int y);
    // Pathway construction.
    void start_path_plan(const std::string& path_type);
    void cancel_construction();                    // leaves mode, drops the plan
    void sync_path_plan();                         // after any construction input
    const world::PathwayPlan* preview_plan();
    void update_cursor_plan();  // tries the path through the tile under the cursor      // plan + stretch to the cursor
    std::vector<bool> blocked_tiles(const std::string& path_type) const;                     // under buildings

    void apply_construction(const ConstructionResult& result);
    void toggle_build_menu();
    void render_dev_gui();
    void render_font_test();
    void render_lighting_window();
    /// Re-zooms the camera to `new_zoom`, keeping the viewport center fixed.
    void set_zoom_centered(float new_zoom);
    void render_zoom_overlay();
    // UI scaling (ui/scaling.h). The HUD, panels and on-screen text are laid out
    // on a canvas of the window size divided by ui_scale_; the map is not scaled.
    // The Episode Map is one fixed screen, so it instead fills what it can of
    // the window.
    void update_ui_layout();                       // follows the window size
    float view_scale() const;                      // of the current view's canvas
    SDL_Event to_ui_coords(SDL_Event event) const;  // mouse positions onto the canvas

    // Construction mode helpers.
    void rebuild_build_menu_data();
    void on_build_menu_item_selected(const std::string& id);
    void render_construction_overlays();
    void render_hud_overlay();
    // Converts screen pixel → isometric tile (no height correction; good enough for Stage 2).
    bool pick_tile_from_mouse(int screen_x, int screen_y, int& out_tx, int& out_ty) const;

    SDL_Window*   window_   = nullptr;
    SDL_Renderer* renderer_ = nullptr;
    const data::DataRegistry* registry_ = nullptr;

    sim::GameSession* session_ = nullptr;
    world::World*     world_   = nullptr;  // the session's
    std::string       dev_episode_;
    std::vector<std::unique_ptr<render::TerrainTileset>>  terrain_tilesets_;
    std::vector<std::unique_ptr<render::TerrainRenderer>> terrain_renderers_;
    render::Camera camera_;

    View view_ = View::Terrain;
    std::unique_ptr<SpriteCache>    view_sprites_;
    std::unique_ptr<RegionMapView>  region_view_;
    std::unique_ptr<EpisodeMapView> episode_view_;

    std::string current_episode_id_;
    int         selected_episode_index_ = 0;
    int         active_region_index_    = 0;

    /// Loaded sprites of placed buildings, by building id.
    std::map<std::string, AnchoredSprite>  building_sprites_;
    std::map<std::string, AnchoredSprite>  decoration_sprites_;
    std::map<std::string, AnchoredSprite>  bridge_sprites_;  // "terrain.brid.<v>" / "terrain.rbrd.<v>"
    AnchoredSprite                         path_marker_;     // "ui.m_ui.cons.endp"

    ui::UIManager                          ui_manager_;
    float                                  ui_scale_ = 1.0f;
    int                                    ui_w_ = 0;  // UI canvas size
    int                                    ui_h_ = 0;
    std::map<std::string, render::Texture> ui_textures_;
    ui::ConsSkin                           cons_skin_;
    std::map<std::string, ui::SkinSprite>  path_skin_sprites_;  // "trai"/"road"/"rail"/"cana"

    bool pan_left_  = false;
    bool pan_right_ = false;
    bool pan_up_    = false;
    bool pan_down_  = false;

    bool wants_quit_           = false;
    bool wants_main_menu_      = false;
    bool show_dev_gui_         = false;
    bool show_lighting_window_ = false;
    bool show_font_test_       = false;
    bool show_zoom_overlay_    = false;

    std::vector<SignpostWindow*> signpost_windows_;  // owned by ui_manager_
    ui::Widget*  build_menu_ptr_ = nullptr;
    ui::HudBars* hud_ptr_        = nullptr;

    // Construction mode.
    std::optional<world::PathwayPlan> path_plan_;
    std::optional<world::PathwayPlan> preview_plan_;  // cache, see preview_plan()
    bool cursor_valid_ = false;  // for the tile preview_plan_ was tried with
    int preview_tx_ = -1;
    int preview_ty_ = -1;
    ConstructionMode        construction_mode_;
    std::vector<Message> messages_;
    std::set<std::string> shown_tips_;
    render::AreaOverlayRenderer overlay_renderer_;
    ui::BuildMenuData       build_menu_data_;
    bool                    build_menu_data_built_ = false;
    bool                    sim_paused_            = false;

    struct RenderDefaults {
        float slope_gradient_scale;
        float ambient_r;
        float ambient_g;
        float ambient_b;
        float vertex_color_scale;
        float alti_scale_factor;
        float pixels_per_world_height_unit;
    };
    RenderDefaults render_defaults_ = {};
};

}  // namespace opente::gameplay
