#pragma once

#include <SDL.h>

#include <array>
#include <map>
#include <memory>
#include <random>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "audio/audio_system.h"
#include "core/scene.h"
#include "data/registry.h"
#include "gameplay/advances_controller.h"
#include "gameplay/anim_script.h"
#include "gameplay/construction_controller.h"
#include "gameplay/dev_tools.h"
#include "gameplay/episode_map_view.h"
#include "gameplay/map_windows.h"
#include "gameplay/merchants_controller.h"
#include "gameplay/message_stack.h"
#include "gameplay/region_map_view.h"
#include "gameplay/routes_controller.h"
#include "gameplay/side_panel.h"
#include "input/key_bindings.h"
#include "render/anchored_sprite.h"
#include "render/area_overlay.h"
#include "render/camera.h"
#include "render/sprite_cache.h"
#include "render/terrain_renderer.h"
#include "render/terrain_tileset.h"
#include "ui/manager.h"
#include "world/world.h"

namespace opente::ui { class HudBars; }
namespace opente::sim {
class GameSession;
struct Merchant;
}  // namespace opente::sim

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
                  audio::AudioSystem& audio,
                  const input::KeyBindings& keys,
                  sim::GameSession& session);

    ~GameplayScene();

    bool handle_event(const SDL_Event& event) override;
    void update(float dt) override;
    void render() override;
    bool wants_main_menu() const override { return wants_main_menu_; }
    /// Call on leaving for the main menu, so the game can be resumed.
    void suspend();
    /// The episode the dev GUI asked to start, or empty.
    std::string take_dev_episode() { return std::exchange(dev_episode_, {}); }

private:
    /// The three views of the world.
    enum class View { Terrain, Region, Episode };

    void build_world_views();
    /// Opens the side panel of a HUD mode in place of any other; "" closes
    /// whichever is open. The HUD's button follows.
    void show_side_panel(std::string mode);
    void stop_panning();
    /// Whether a question is up, which holds everything else.
    bool question_open() const { return advances_.dialog_open() || routes_.dialog_open(); }
    /// Tells the player what has happened to their merchants on the way.
    void announce_trade_events();
    /// The right edge of whichever side panel is open, 0 if none.
    int panel_right() const;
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
    void play_region_music();
    /// Tells the audio where the view is and which markets are around it.
    void update_audio(float dt);
    int ambient_region_ = -1;
    std::size_t ambient_markets_ = 0;
    /// Sounds the houses that came and went, and explains the first loss.
    void announce_house_events();
    bool told_of_leavers_ = false;
    render::TerrainRenderer& active_terrain_renderer() const;
    void load_sprites();
    void render_decorations();
    void render_bridges();
    void render_buildings();
    void render_merchant(const sim::Merchant& merchant);
    /// Loaded transporter sprites, by sprite id.
    std::map<std::string, render::AnchoredSprite> unit_sprites_;
    /// Where the name of the building at a tile is written: the text's left
    /// edge and baseline.
    SDL_Point name_label_origin(const render::BitmapFont& font, int tx, int ty,
                                const std::string& name, const std::string& sprite_id);
    /// The names of markets, and over signposts of the regions they lead to.
    void render_name_labels();
    bool name_labels_ = true;
    void render_merchant_names();
    bool merchant_names_ = true;
    /// The merchant on the tile under the pointer, in the terrain view.
    const sim::Merchant* hovered_merchant() const;
    const render::AnchoredSprite* building_sprite(const std::string& building_id);
    /// Draws a sprite standing on the ground. `offset` is in map pixels.
    void draw_on_terrain(const render::AnchoredSprite& sprite, double tx, double ty,
                         SDL_Point offset = {0, 0}) const;
    /// The ownership flags of a headquarters or workshop.
    void render_flags(const world::PlacedBuilding& building);
    /// The frame a building shows: a working farm or mine is animated.
    /// `sprite` is the key of its still sprite.
    int animation_frame(const world::PlacedBuilding& building, const std::string& sprite);
    std::map<std::tuple<int, int, int>, AnimScript> animations_;  // region, x, y
    std::mt19937 animation_random_;
    /// Where a tile is drawn on the UI canvas, in the terrain view.
    SDL_Point canvas_position(int tx, int ty) const;
    /// Opens the window of the signpost drawn at a screen position, if any.
    bool open_signpost_window_at(int screen_x, int screen_y);
    /// The signpost on the tile at a screen position, if any.
    const world::SpecialPoint* signpost_at(int screen_x, int screen_y) const;
    /// The building on the tile at a screen position, if any.
    const world::PlacedBuilding* building_at(int screen_x, int screen_y) const;
    /// Opens the window of the building drawn at a screen position, if any.
    bool open_building_window_at(int screen_x, int screen_y);
    /// The pointer on the UI canvas, if it is over the Terrain or Region Map with
    /// nothing on top of it and nothing being placed.
    std::optional<SDL_Point> pointer_on_map() const;
    /// The building under the pointer, if it is on the map.
    const world::PlacedBuilding* hovered_building() const;
    /// The signpost under the pointer, if it is on the map.
    const world::SpecialPoint* hovered_signpost() const;
    /// The market under the pointer on the Terrain view, if it is free to be shown.
    const world::PlacedBuilding* hovered_market() const;
    /// Puts what is under the pointer into the bottom bar.
    void update_hint();
    /// The radius of the hovered market, and the one an upgrade button offers.
    void render_market_radii();
    render::AreaOverlayRenderer upgrade_overlay_;
    /// Re-zooms the camera to `new_zoom`, keeping the viewport center fixed.
    void set_zoom_centered(float new_zoom);
    // UI scaling (ui/scaling.h). The HUD, panels and on-screen text are laid out
    // on a canvas of the window size divided by ui_scale_; the map is not scaled.
    // The Episode Map is one fixed screen, so it instead fills what it can of
    // the window.
    void update_ui_layout();                       // follows the window size
    float view_scale() const;                      // of the current view's canvas
    void update_dialog_canvas();                   // tells the pop-up that canvas's size
    SDL_Event to_ui_coords(SDL_Event event) const;  // mouse positions onto the canvas

    /// The large "Paused" notice at the bottom right, shown while the game is
    /// paused or something is being placed. Placed from the bottom right corner
    /// of the view's screen, in canvas coordinates.
    void render_hud_overlay(int screen_right, int screen_bottom);
    /// The tile drawn at a screen position, allowing for its height.
    SDL_Point pick_tile_from_mouse(int screen_x, int screen_y) const;

    SDL_Window*   window_   = nullptr;
    SDL_Renderer* renderer_ = nullptr;
    const data::DataRegistry* registry_ = nullptr;

    audio::AudioSystem* audio_ = nullptr;
    const input::KeyBindings* keys_ = nullptr;
    sim::GameSession* session_ = nullptr;
    world::World*     world_   = nullptr;  // the session's
    std::string       dev_episode_;
    std::vector<std::unique_ptr<render::TerrainTileset>>  terrain_tilesets_;
    std::vector<std::unique_ptr<render::TerrainRenderer>> terrain_renderers_;
    render::Camera camera_;
    int active_region_index_ = 0;

    /// Loaded sprites of placed buildings, by building id.
    std::map<std::string, render::AnchoredSprite> building_sprites_;
    std::map<std::string, render::AnchoredSprite> decoration_sprites_;
    std::map<std::string, render::AnchoredSprite> bridge_sprites_;  // by sprite id

    ui::UIManager ui_manager_;
    ui::HudBars*  hud_ptr_  = nullptr;  // owned by ui_manager_
    float         ui_scale_ = 1.0f;
    int           ui_w_     = 0;  // UI canvas size
    int           ui_h_     = 0;

    View view_ = View::Terrain;
    // The members below hold references to the ones above and to each other.
    render::SpriteCache    view_sprites_;
    RegionMapView          region_view_;
    EpisodeMapView         episode_view_;
    MessageStack           messages_;
    ConstructionController construction_;
    AdvancesController     advances_;
    MerchantsController    merchants_;
    RoutesController       routes_;
    MapWindows             windows_;
    DevTools               dev_tools_;

    /// The side panels by the HUD mode that opens each.
    struct ModePanel {
        const char* mode;
        SidePanel* panel;
    };
    const std::array<ModePanel, 4> side_panels_{{{"play", &merchants_},
                                                 {"rout", &routes_},
                                                 {"cons", &construction_},
                                                 {"tech", &advances_}}};

    bool pan_left_  = false;
    bool pan_right_ = false;
    bool pan_up_    = false;
    bool pan_down_  = false;

    bool wants_main_menu_ = false;
};

}  // namespace opente::gameplay
