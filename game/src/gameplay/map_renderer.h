#pragma once

#include <SDL.h>

#include <map>
#include <optional>
#include <random>
#include <string>
#include <tuple>

#include "data/registry.h"
#include "gameplay/anim_script.h"
#include "gameplay/terrain_view.h"
#include "render/anchored_sprite.h"
#include "world/pathway.h"

namespace opente::sim {
class GameSession;
struct Merchant;
}  // namespace opente::sim

namespace opente::gameplay {

/// The id of the sprite a building or signpost is drawn with, leaving out any
/// animation.
std::string still_sprite_id(const world::PlacedBuilding& building);
std::string still_sprite_id(const world::SpecialPoint& sign);

/// Draws what stands on the terrain: bridges, decorations, buildings with their
/// flags and animations, signposts and merchants.
class MapRenderer {
public:
    MapRenderer(SDL_Renderer* renderer, const data::DataRegistry& registry,
                const sim::GameSession& session, render::AnchoredSpriteCache& sprites)
        : renderer_(renderer), registry_(&registry), session_(&session), sprites_(&sprites) {}

    /// `planned` holds the tiles a path under construction would change, null if
    /// there is none; `pinned` is a building waiting to be confirmed.
    void render(const TerrainView& view, const world::PathwayPlan::Tiles* planned,
                const std::optional<world::PlacedBuilding>& pinned);

    /// Starts every building animation afresh.
    void reset_animations() { animations_.clear(); }

private:
    void render_bridges(const TerrainView& view, const world::PathwayPlan::Tiles* planned);
    void render_decorations(const TerrainView& view);
    void render_buildings(const TerrainView& view,
                          const std::optional<world::PlacedBuilding>& pinned);
    /// The ownership flags of a headquarters or workshop.
    void render_flags(const TerrainView& view, const world::PlacedBuilding& building);
    void render_merchant(const TerrainView& view, const sim::Merchant& merchant);
    /// Draws a sprite standing on the ground. `offset` is in map pixels.
    void draw(const TerrainView& view, const render::AnchoredSprite& sprite, double tx, double ty,
              SDL_Point offset = {0, 0}) const;
    /// The frame a building shows: a working farm or mine is animated.
    /// `sprite` is the id of its still sprite.
    int animation_frame(int region, const world::PlacedBuilding& building,
                        const std::string& sprite);

    SDL_Renderer* renderer_;
    const data::DataRegistry* registry_;
    const sim::GameSession* session_;
    render::AnchoredSpriteCache* sprites_;
    std::map<std::tuple<int, int, int>, AnimScript> animations_;  // by region, x, y
    std::mt19937 animation_random_;
};

}  // namespace opente::gameplay
