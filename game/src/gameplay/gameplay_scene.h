#pragma once

#include <SDL.h>

#include <nlohmann/json.hpp>

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "audio/audio_system.h"
#include "core/scene.h"
#include "data/registry.h"
#include "gameplay/advances_controller.h"
#include "gameplay/combat_controller.h"
#include "gameplay/construction_controller.h"
#include "gameplay/dev_tools.h"
#include "gameplay/episode_map_view.h"
#include "gameplay/graduation_controller.h"
#include "gameplay/map_labels.h"
#include "gameplay/map_renderer.h"
#include "gameplay/map_windows.h"
#include "gameplay/merchants_controller.h"
#include "gameplay/message_stack.h"
#include "gameplay/popup.h"
#include "gameplay/region_map_view.h"
#include "gameplay/routes_controller.h"
#include "gameplay/side_panel.h"
#include "gameplay/terrain_view.h"
#include "gameplay/tips.h"
#include "core/settings.h"
#include "input/key_bindings.h"
#include "render/anchored_sprite.h"
#include "render/camera.h"
#include "render/sprite_cache.h"
#include "render/terrain_renderer.h"
#include "render/terrain_tileset.h"
#include "ui/manager.h"
#include "world/world.h"

namespace opente::ui { class HudBars; }
namespace opente::sim {
class GameSession;
struct ActiveEvent;
struct Merchant;
}  // namespace opente::sim

namespace opente::gameplay {

/// The main in-game view: the camera, input, and which of the maps, panels and
/// windows are up. The game itself lives in the GameSession it is given; this
/// owns only what is needed to show and drive it. App keeps it alive while the
/// main menu is up.
class GameplayScene : public core::Scene {
public:
    GameplayScene(SDL_Window* window,
                  SDL_Renderer* renderer,
                  const data::DataRegistry& registry,
                  audio::AudioSystem& audio,
                  const input::KeyBindings& keys,
                  const core::UserSettings& settings,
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

    // --- Saved games ---

    /// What of the view is kept with a save: where the camera is, and which
    /// tips have been given.
    nlohmann::json view_state() const;
    /// Takes up a saved view. Anything missing or unfit is left as it is.
    void restore_view(const nlohmann::json& view);
    /// Whether the game is in a state to be saved without the player asking.
    bool can_save() const { return !question_open(); }
    /// Whether the player has pressed for a quick save since last asked.
    bool take_quick_save() { return std::exchange(wants_quick_save_, false); }
    /// A message to the player, as when a save is made.
    void announce(const std::string& text, bool failed);

private:
    /// The three views of the world.
    enum class View { Terrain, Region, Episode };

    /// A side panel and the HUD mode that opens it.
    struct ModePanel {
        const char* mode;
        SidePanel* panel;
    };

    // --- Views, regions and the camera ---

    void build_world_views();
    void set_view(View view);
    void activate_region(int index);
    const world::Region& active_region() const { return world_->region(active_region_index_); }
    render::TerrainRenderer& active_terrain_renderer() const {
        return *terrain_renderers_[static_cast<std::size_t>(active_region_index_)];
    }
    /// The active region as the camera now shows it.
    TerrainView terrain_view() const {
        return {active_region(), active_region_index_, active_terrain_renderer(), camera_};
    }
    SDL_Point window_size() const;
    /// The point of the world in the middle of the window.
    render::Vec2 camera_center() const;
    void set_camera_center(render::Vec2 at);
    /// Centres the terrain view's camera on a tile.
    void center_on(int tx, int ty);
    /// Re-zooms the camera to `new_zoom`, keeping the terrain under `anchor`
    /// (window pixels) where it is on screen.
    void set_zoom_at(float new_zoom, render::Vec2 anchor);
    /// `set_zoom_at` the viewport center.
    void set_zoom_centered(float new_zoom);
    /// Ends any scrolling by the keys or by dragging.
    void stop_panning();
    /// Middle-button dragging, which takes the map along with the pointer. True
    /// if the event was part of a drag.
    bool handle_drag(const SDL_Event& event);
    /// Moves the terrain view for the pan keys and for a pointer at the edge of
    /// the window.
    void scroll_camera(float dt);
    /// Where the pointer is for edge scrolling; empty if it is off the window.
    std::optional<SDL_Point> pointer_in_window() const;

    // --- UI scaling (ui/scaling.h) ---
    // The HUD, panels and on-screen text are laid out on a canvas of the window
    // size divided by ui_scale_; the map is not scaled. The Episode Map is one
    // fixed screen, so it instead fills what it can of the window.

    void update_ui_layout();                       // follows the window size
    float view_scale() const;                      // of the current view's canvas
    SDL_Point canvas_size(float scale) const;      // of a canvas that covers the window
    SDL_Event to_ui_coords(SDL_Event event) const;  // mouse positions onto the canvas
    /// Where a tile is drawn on the UI canvas, in the terrain view.
    SDL_Point canvas_position(int tx, int ty) const;
    /// The part of the UI canvas the Region Map fills, between the HUD bars.
    ui::Rect region_map_area() const;

    // --- Panels and windows ---

    /// Opens the side panel of a HUD mode in place of any other; "" closes
    /// whichever is open. The HUD's button follows.
    void show_side_panel(std::string mode);
    /// Closes a mode's side panel if it is open, and opens it if not.
    void toggle_side_panel(const std::string& mode);
    /// The right edge of whichever side panel is open, 0 if none.
    int panel_right() const;
    /// The pop-up that is open, or null. While there is one it holds everything
    /// else.
    Popup* open_popup() const;
    bool question_open() const { return open_popup() != nullptr; }
    /// Opens the window of the signpost drawn at a screen position, if any.
    bool open_signpost_window_at(SDL_Point screen);
    /// Opens the window of the building drawn at a screen position, if any.
    bool open_building_window_at(SDL_Point screen);
    /// Input while the Region Map or Episode Map is up.
    bool handle_map_view_event(const SDL_Event& event, const SDL_Event& ui_event);

    // --- What is under the pointer; null if it is not free to be shown ---

    /// The pointer on the UI canvas, if it is over the Terrain or Region Map with
    /// nothing on top of it and nothing being placed.
    std::optional<SDL_Point> pointer_on_map() const;
    /// The tile under a pointer that is on the Region Map.
    std::optional<world::Tile> region_map_tile(SDL_Point pointer) const;
    const world::PlacedBuilding* hovered_building() const;
    const world::SpecialPoint* hovered_signpost() const;
    /// Only in the terrain view.
    const sim::Merchant* hovered_merchant() const;

    // --- Every frame ---

    /// Shows the session's date, speed and treasury on the HUD.
    void update_hud_state();
    /// Puts what is under the pointer into the bottom bar.
    void update_hint();
    /// Tells the audio where the view is and which markets are around it.
    void update_audio(float dt);
    /// Sounds the houses that came and went, and gives the tip on a loss.
    void announce_house_events();
    /// Tells the player of the events that have started and ended.
    void announce_events();
    /// The event whose icon is at a point of the UI canvas, or null. Only the
    /// terrain and region views show them.
    const sim::ActiveEvent* event_under(int ux, int uy) const;
    /// Tells the player what has happened to their merchants on the way.
    void announce_trade_events();
    void play_region_music();
    /// The radius of the hovered market, and the one an upgrade button offers.
    void render_market_radii();
    /// The large "Paused" notice, shown while the game is paused, a pop-up holds
    /// it or something is being placed. It is placed from the bottom right corner
    /// of the view's screen, in canvas coordinates.
    void render_hud_overlay(int screen_right, int screen_bottom);

    SDL_Window*   window_   = nullptr;
    SDL_Renderer* renderer_ = nullptr;
    const data::DataRegistry* registry_ = nullptr;

    audio::AudioSystem* audio_ = nullptr;
    const input::KeyBindings* keys_ = nullptr;
    const core::UserSettings* settings_ = nullptr;
    sim::GameSession* session_ = nullptr;
    world::World*     world_   = nullptr;  // the session's
    std::string       dev_episode_;
    std::vector<std::unique_ptr<render::TerrainTileset>>  terrain_tilesets_;
    std::vector<std::unique_ptr<render::TerrainRenderer>> terrain_renderers_;
    render::Camera camera_;
    int active_region_index_ = 0;

    ui::UIManager ui_manager_;
    ui::HudBars*  hud_ptr_  = nullptr;  // owned by ui_manager_
    float         ui_scale_ = 1.0f;
    int           ui_w_     = 0;  // UI canvas size
    int           ui_h_     = 0;

    View view_ = View::Terrain;
    // The members below hold references to the ones above and to each other.
    render::SpriteCache         view_sprites_;
    render::AnchoredSpriteCache map_sprites_;
    MapRenderer            map_renderer_;
    MapLabels              map_labels_;
    RegionMapView          region_view_;
    EpisodeMapView         episode_view_;
    MessageStack           messages_;
    Tips                   tips_;
    ConstructionController construction_;
    AdvancesController     advances_;
    MerchantsController    merchants_;
    RoutesController       routes_;
    MapWindows             windows_;
    CombatController       combat_;
    GraduationController   graduation_;
    DevTools               dev_tools_;

    const std::array<ModePanel, 4> side_panels_{{{"play", &merchants_},
                                                 {"rout", &routes_},
                                                 {"cons", &construction_},
                                                 {"tech", &advances_}}};
    /// The first that has something to ask is opened.
    const std::array<Popup*, 4> popups_{&combat_, &graduation_, &advances_, &routes_};

    bool pan_left_  = false;
    bool pan_right_ = false;
    bool pan_up_    = false;
    bool pan_down_  = false;
    bool dragging_  = false;  // the map, by the middle button

    // The region and number of markets the audio was last told of.
    int         ambient_region_  = -1;
    std::size_t ambient_markets_ = 0;

    bool wants_main_menu_ = false;
    bool wants_quick_save_ = false;
};

}  // namespace opente::gameplay
