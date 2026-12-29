#pragma once

#include <SDL.h>

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "data/registry.h"
#include "render/font_cache.h"
#include "render/terrain_renderer.h"
#include "sim/merchant.h"
#include "world/world.h"

namespace opente::gameplay {

/// The "Disable Combat" preference, set from the developer windows. It holds
/// for every game until the program ends.
inline bool g_disable_combat = false;

/// The "Turn off random events" and "Turn off historical events" preferences,
/// set from the developer windows. A game takes them as they are when it is
/// started, and keeps them.
inline bool g_disable_random_events = false;
inline bool g_disable_historical_events = false;

/// The developer windows: episode and region switching, terrain and lighting
/// controls, UI scale, zoom readout and a font test. Edits rendering settings
/// directly; anything that changes the game goes through the callbacks.
class DevTools {
public:
    /// What the windows show this frame.
    struct State {
        const data::DataRegistry& registry;
        const world::World& world;
        const std::string& episode_id;
        int region_index;
        render::TerrainRenderer& terrain;
        float zoom;
        int canvas_w;  // UI canvas
        int canvas_h;
        float ui_scale;
        const std::vector<std::string>& advances;  // ids, the episode's order
        const std::vector<sim::Merchant>& merchants;
    };

    DevTools();

    std::function<void(const std::string& id)> on_episode_selected;
    std::function<void(int index)> on_region_selected;
    std::function<void(float zoom)> on_zoom_selected;
    std::function<void(const std::string& building_id)> on_spawn_selected;
    std::function<void(const std::string& advance_id)> on_advance_preview;

    std::function<void(int merchant, const std::string& transporter)> on_merchant_transporter;
    /// Returns false if an event of the type can happen nowhere.
    std::function<bool(const std::string& type)> on_event_forced;

    /// Offers a merchant a new ability. Returns false if it can learn no more.
    std::function<bool(int merchant)> on_ability_offered;

    /// Brings bandits on a merchant. Returns false if none can be raised there.
    std::function<bool(int merchant)> on_ambush;

    /// The merchant a left click on the map now sends there, if any.
    std::optional<int> merchant_to_send() const {
        return show_send_ ? send_merchant_ : std::nullopt;
    }

    void toggle() { show_main_ = !show_main_; }
    void render(SDL_Renderer* renderer, render::FontCache& fonts, const State& state);
    /// The zoom readout, drawn on the UI canvas under the top bar.
    void render_zoom_overlay(SDL_Renderer* renderer, render::FontCache& fonts, float zoom,
                             int canvas_w) const;

private:
    void render_main(const State& state);
    void render_episode_section(const State& state);
    void render_spawn(const State& state);
    void render_advance(const State& state);
    void render_send(const State& state);
    void render_events(const State& state);
    void render_terrain_section(render::TerrainRenderer& terrain);
    void render_interface_section(const State& state);
    void render_font_test(SDL_Renderer* renderer, render::FontCache& fonts);
    void render_lighting(render::TerrainRenderer& terrain);

    bool show_main_         = false;
    bool show_spawn_        = false;
    bool show_advance_      = false;
    bool show_send_         = false;
    std::optional<int> send_merchant_;  // index into `State::merchants`
    bool show_events_       = false;
    std::string event_result_;  // what came of the last event asked for
    std::string ambush_result_;
    bool show_lighting_     = false;
    bool show_font_test_    = false;
    bool show_zoom_overlay_ = false;

    /// The lighting settings as they were when the game opened.
    struct LightingDefaults {
        float slope_gradient_scale;
        float ambient_r;
        float ambient_g;
        float ambient_b;
        float vertex_color_scale;
    };
    LightingDefaults defaults_;
};

}  // namespace opente::gameplay
