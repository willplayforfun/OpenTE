#include "gameplay/map_renderer.h"

#include <algorithm>
#include <array>
#include <vector>

#include "data/building_id.h"
#include "sim/game_session.h"

namespace opente::gameplay {

namespace {

// Sprite id prefixes. A bridge deck's is followed by a `world::bridge_variant`.
const std::string kBuildingPrefix = "bldg.";
const std::string kRoadDeckPrefix = "terrain.brid.";
const std::string kRailDeckPrefix = "terrain.rbrd.";

/// A waving flag hangs still (frame 0) for 2 s, then loops frames 1..11.
int waving_flag_frame(double ms) {
    constexpr double kStartMs = 2000.0;
    constexpr double kFrameMs = 100.0;
    constexpr int kWaveFrames = 11;
    if (ms < kStartMs) return 0;
    return 1 + static_cast<int>(static_cast<long long>((ms - kStartMs) / kFrameMs) % kWaveFrames);
}

/// A signpost as a one-tile building. Its art is shared by all cultures.
world::PlacedBuilding as_building(const world::SpecialPoint& sign) {
    const world::Tile tile = world::tile_of(sign.x, sign.y);
    world::PlacedBuilding building{"cher." + sign.kind, tile.x, tile.y};
    building.rotation = sign.rotation;
    return building;
}

}  // namespace

std::string still_sprite_id(const world::PlacedBuilding& building) {
    std::string id = kBuildingPrefix + building.id;
    if (building.rotation) id += ".rot" + std::to_string(building.rotation);
    return id;
}

std::string still_sprite_id(const world::SpecialPoint& sign) {
    return still_sprite_id(as_building(sign));
}

void MapRenderer::render(const TerrainView& view, const world::PathwayPlan::Tiles* planned,
                         const std::optional<world::PlacedBuilding>& pinned) {
    render_bridges(view, planned);
    render_decorations(view);
    render_buildings(view, pinned);
}

void MapRenderer::draw(const TerrainView& view, const render::AnchoredSprite& sprite, double tx,
                       double ty, SDL_Point offset) const {
    render::draw_anchored(renderer_, view.camera, sprite, static_cast<float>(tx),
                          static_cast<float>(ty), view.terrain.sample_height(tx, ty), offset);
}

void MapRenderer::render_bridges(const TerrainView& view,
                                 const world::PathwayPlan::Tiles* planned) {
    const world::Region& region = view.region;
    struct Deck { int tx; int ty; float altitude; const render::AnchoredSprite* sprite; };
    std::vector<Deck> decks;
    for (int ty = 0; ty < region.height(); ++ty) {
        for (int tx = 0; tx < region.width(); ++tx) {
            const world::TileConnectivity* tile = &region.connectivity_at(tx, ty);
            if (planned) {
                const auto found = planned->find(ty * region.width() + tx);
                if (found != planned->end()) tile = &found->second;
            }
            const int variant = world::bridge_variant(*tile);
            if (variant == 0) continue;
            const render::AnchoredSprite* sprite = sprites_->get(
                (tile->rail ? kRailDeckPrefix : kRoadDeckPrefix) + std::to_string(variant));
            // A bridge is level: its tiles share one altitude, whatever the
            // ground below them does.
            if (sprite) decks.push_back({tx, ty, static_cast<float>(tile->bridge), sprite});
        }
    }
    // Back to front, so that long decks overlap correctly.
    std::sort(decks.begin(), decks.end(), [](const Deck& a, const Deck& b) {
        return a.tx + a.ty < b.tx + b.ty;
    });
    for (const Deck& d : decks)
        render::draw_anchored(renderer_, view.camera, *d.sprite, static_cast<float>(d.tx),
                              static_cast<float>(d.ty), d.altitude);
}

void MapRenderer::render_decorations(const TerrainView& view) {
    for (const world::Decoration& decoration : view.region.decorations())
        if (const render::AnchoredSprite* sprite = sprites_->get(decoration.sprite))
            draw(view, *sprite, decoration.x, decoration.y);
}

void MapRenderer::render_buildings(const TerrainView& view,
                                   const std::optional<world::PlacedBuilding>& pinned) {
    std::vector<world::PlacedBuilding> draws = view.region.buildings();
    constexpr int kNoFlags = -1;  // the pinned preview is not a building yet
    if (pinned) {
        draws.push_back(*pinned);
        draws.back().owner = kNoFlags;
    }
    for (const world::SpecialPoint& sign : view.region.special_points())
        draws.push_back(as_building(sign));
    // Back to front by the footprint's nearest corner.
    std::stable_sort(draws.begin(), draws.end(),
                     [](const world::PlacedBuilding& a, const world::PlacedBuilding& b) {
                         return a.x + a.y + a.width + a.height < b.x + b.y + b.width + b.height;
                     });
    // A merchant goes just before the first building that stands in front of
    // them: one whose footprint reaches past their tile both ways.
    std::vector<std::vector<const sim::Merchant*>> before(draws.size() + 1);
    for (const sim::Merchant& m : session_->merchants()) {
        if (m.region != view.region_index || m.inside) continue;
        // Boats sort as if further back, so that what overhangs the water
        // covers them.
        const double back = registry_->transporter(m.transporter).is_boat ? 3.0 : 0.0;
        std::size_t at = 0;
        while (at < draws.size() && !(m.x - back < draws[at].x + draws[at].width &&
                                      m.y - back < draws[at].y + draws[at].height))
            ++at;
        before[at].push_back(&m);
    }
    for (std::size_t i = 0; i < draws.size(); ++i) {
        for (const sim::Merchant* m : before[i]) render_merchant(view, *m);
        const world::PlacedBuilding& b = draws[i];
        std::string id = still_sprite_id(b);
        // Some buildings look the same whichever way they face.
        if (b.rotation && !sprites_->get(id)) id = kBuildingPrefix + b.id;
        if (const int frame = animation_frame(view.region_index, b, id); frame > 0)
            id += ".f" + std::to_string(frame);
        if (const render::AnchoredSprite* sprite = sprites_->get(id))
            draw(view, *sprite, b.x, b.y);
        if (b.owner != kNoFlags) render_flags(view, b);
    }
    for (const sim::Merchant* m : before[draws.size()]) render_merchant(view, *m);
}

// A headquarters' flags always wave. A workshop's waves only while it is
// producing.
void MapRenderer::render_flags(const TerrainView& view, const world::PlacedBuilding& building) {
    const auto type = registry_->buildings().find(building.id);
    if (type == registry_->buildings().end() || type->second.flags.empty()) return;
    const bool waving =
        type->second.type == "bdep" ||
        session_->economy().producing(view.region_index, building.x, building.y);
    const int frame = waving ? waving_flag_frame(session_->animation_ms()) : 0;
    const render::AnchoredSprite* sprite =
        sprites_->get(kBuildingPrefix + "flag.pla" +
                      std::to_string(session_->colour_of(building.owner)) + "." +
                      std::to_string(frame));
    if (!sprite) return;
    for (const std::array<int, 2>& at : type->second.flags)
        draw(view, *sprite, building.x, building.y, {at[0], at[1]});
}

int MapRenderer::animation_frame(int region, const world::PlacedBuilding& building,
                                 const std::string& sprite) {
    const auto type = registry_->buildings().find(building.id);
    if (type == registry_->buildings().end() || type->second.type != "bres") return 0;
    const std::tuple<int, int, int> at{region, building.x, building.y};
    if (!session_->economy().producing(region, building.x, building.y)) {
        animations_.erase(at);  // it starts afresh when work does
        return 0;
    }

    int frames = 1;
    while (sprites_->get(sprite + ".f" + std::to_string(frames))) ++frames;
    if (frames == 1) return 0;

    auto running = animations_.find(at);
    // A script that plays once is run again for as long as work goes on.
    if (running == animations_.end() || running->second.finished()) {
        // The building's own script, else the one it names, else its
        // category's, else the default.
        std::string script;
        for (const std::string& name : {data::building_tag(building.id), type->second.anim,
                                        type->second.category, std::string("defa")}) {
            script = registry_->animation(name);
            if (!script.empty()) break;
        }
        running = animations_
                      .insert_or_assign(
                          at, AnimScript(script, frames, session_->animation_ms()))
                      .first;
    }
    return running->second.frame(session_->animation_ms(), animation_random_);
}

void MapRenderer::render_merchant(const TerrainView& view, const sim::Merchant& merchant) {
    int frames = 1;
    if (const auto* rows = registry_->unit_rows(merchant.transporter)) {
        const auto row = rows->find("row0");
        if (row != rows->end() && row->second.frames > 0) frames = row->second.frames;
    }
    const render::AnchoredSprite* sprite =
        sprites_->get("unit." + merchant.transporter + ".pla" +
                      std::to_string(session_->colour_of(merchant.owner)) + ".row0.dir" +
                      std::to_string(merchant.direction) + "." +
                      std::to_string(merchant.frame % frames));
    if (sprite) draw(view, *sprite, merchant.x, merchant.y);
}

}  // namespace opente::gameplay
