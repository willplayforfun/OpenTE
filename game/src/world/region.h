#pragma once

// A loaded `game_data/maps/<id>.json` -- terrain grid plus static decorations/cities/regions. 
// See spec/world-and-maps.md "Map data".

#include <array>
#include <cstdint>
#include <filesystem>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "world/map_data.h"

namespace opente::world {

/// The networks on a tile: which neighbours each one connects to, and any
/// bridge.
///
/// Direction bits, clockwise from NW: 0x01=NW, 0x02=N, 0x04=NE, 0x08=E,
/// 0x10=SE, 0x20=S, 0x40=SW, 0x80=W. Trail/road/rail are CARDINAL-ONLY
/// (odd bits; a diagonal route is a staircase of cardinal segments). Canal
/// is the only 8-directional network: a diagonal canal connection is its
/// diagonal bit PLUS both flanking cardinal bits (NE = 0x04|0x02|0x08 =
/// 0x0e), because a diagonal canal run is a two-tile-wide BRAID -- the
/// tiles flanking each step's shared corner carry corner-bend channel
/// pieces.
struct TileConnectivity {
    std::uint8_t trail  = 0;
    std::uint8_t road   = 0;  // where both connect, the road is drawn
    std::uint8_t rail   = 0;
    std::uint8_t canal  = 0;
    /// The altitude of the bridge deck, in `alti` units; 0xff = no bridge.
    std::uint8_t bridge = 0xff;
    /// Which ends of the bridge are at this tile: 0x10 = N, 0x20 = E, 0x40 = S, 0x80 = W.
    std::uint8_t bridge_aux = 0;
};

/// Packs the cardinal bits of a connectivity byte into bits 0-3: N, E, S, W.
inline int pack_cardinals(std::uint8_t directions) {
    return ((directions >> 1) & 1) | ((directions >> 2) & 2) |
           ((directions >> 3) & 4) | ((directions >> 4) & 8);
}

/// Which bridge deck sprite the tile shows, or 0 if it has no deck.
inline int bridge_variant(const TileConnectivity& c) {
    if (c.bridge == 0xff) return 0;
    return pack_cardinals(c.trail ? c.trail : c.road ? c.road : c.rail) + c.bridge_aux;
}

/// The terrain page of open sea.
inline constexpr int kOpenSeaPage = 2;

/// Small terrain-type enum (world-and-maps.md).
/// Values are the bytes stored in `terrain.data` after RLE decoding -- see
/// `tools/extractor/maps/region.py`'s `_TERRAIN_TYPES` (must stay in sync).
///
/// DeepWater/ShallowWater are derived from the tile's texture page
/// (`mapp.terr` low nibble: page 1 = deep, page 2 = seas/shallow), so they
/// agree with the renderer's `texture_index <= 2` water test. Buildable vs
/// Impassable is only a rough guess from the height band so far.
enum class TerrainType : std::uint8_t {
    DeepWater    = 0,
    ShallowWater = 1,
    Buildable    = 2,
    Impassable   = 3,
};

/// A building standing on the map.
struct PlacedBuilding {
    std::string id;  // key into the buildings table, "<culture>.<id>"
    int x = 0;       // top tile of the footprint
    int y = 0;
    int width = 1;
    int height = 1;
    int radius = 0;  // market radius shape (4/6/8/10); 0 = not a market
    int owner = 0;   // the family's `play` record number (1-4); 0 = unowned
    int rotation = 0;  // which way it faces, 0-3
    std::string name = {};  // a market's own name; empty for anything else
};

class Region {
public:
    /// Loads and decodes `path` (a `maps/<id>.json` file).
    static Region load(const std::filesystem::path& path);

    const std::string& id() const { return id_; }
    const std::string& name() const { return name_; }
    const std::string& episode() const { return episode_; }
    const std::string& culture_set() const { return culture_set_; }
    int width() const { return width_; }
    int height() const { return height_; }
    bool contains(int tx, int ty) const {
        return tx >= 0 && ty >= 0 && tx < width_ && ty < height_;
    }

    /// Returns the terrain type at tile `(tx, ty)`. `tx`/`ty` must be in `[0, width)` / `[0, height)`.
    TerrainType terrain_at(int tx, int ty) const { return terrain_[static_cast<std::size_t>(ty) * width_ + tx]; }

    /// Returns the raw `mapp.alti` byte at tile `(tx, ty)` (`tx`/`ty` must be in `[0, width)` / `[0, height)`). 
    /// Can be converted to world height units -- the renderer instead uses `render::kPixelsPerAltiUnit` to go straight from this byte to a screen-pixel offset.
    std::uint8_t height_at(int tx, int ty) const { return heightmap_[static_cast<std::size_t>(ty) * width_ + tx]; }

    /// Raw `mapp.terr` byte: low nibble = terrain page, bit 0x40 = water.
    std::uint8_t terr_at(int tx, int ty) const { return terr_[static_cast<std::size_t>(ty) * width_ + tx]; }

    /// The terrain page (0-15) of a tile.
    int terrain_page(int tx, int ty) const { return terr_at(tx, ty) & 0x0f; }

    /// Whether a tile holds any water: sea, river or shore.
    bool is_water(int tx, int ty) const { return (terr_at(tx, ty) & 0x40) != 0; }

    /// The map's base `alti` value, used to position the starry backdrop and build the edge skirt.
    std::uint8_t sea_level() const { return sea_level_; }

    /// Returns the texture-page index (1-13) at tile `(tx, ty)`, indexing into `tables/terrain_textures.json`.
    /// `tx`/`ty` must be in `[0, width)` / `[0, height)`.
    /// Maps with no `texture_index` field default to 1 everywhere.
    std::uint8_t texture_index_at(int tx, int ty) const {
        return texture_index_[static_cast<std::size_t>(ty) * width_ + tx];
    }

    /// Returns the network connectivity mask at tile `(tx, ty)`.
    /// `tx`/`ty` must be in `[0, width)` / `[0, height)`.
    /// Seeded at load from the map's authored `mapp.path`/`mapp.brid` arrays
    /// (see `maps/<id>.json` `connectivity`); tiles with no authored network
    /// keep the default mask (`bridge == 0xff`, all other bytes 0).
    const TileConnectivity& connectivity_at(int tx, int ty) const {
        return connectivity_[static_cast<std::size_t>(ty) * width_ + tx];
    }

    /// Replaces the connectivity of the given tiles (keyed `ty * width + tx`),
    /// as built by a `PathwayPlan`.
    void set_connectivity(const std::unordered_map<int, TileConnectivity>& tiles);

    /// Removes the decorations standing on a tile.
    void clear_decorations(int tx, int ty);

    const std::vector<PlacedBuilding>& buildings() const { return buildings_; }
    void add_building(PlacedBuilding building) { buildings_.push_back(std::move(building)); }
    /// Removes the building at `index` in `buildings()`; later ones move down.
    void remove_building(std::size_t index) {
        buildings_.erase(buildings_.begin() + static_cast<std::ptrdiff_t>(index));
    }

    /// The building at `index` passes to another family.
    void set_owner(std::size_t index, int owner) { buildings_[index].owner = owner; }

    /// Changes the terrain page (low nibble of `terr`) of a tile.
    void set_ground(int tx, int ty, int page) {
        const std::size_t i = static_cast<std::size_t>(ty) * width_ + tx;
        terr_[i] = static_cast<std::uint8_t>((terr_[i] & 0xf0) | page);
        texture_index_[i] = static_cast<std::uint8_t>(page);
    }

    const std::vector<MapRegion>& regions() const { return regions_; }
    /// The places where buildings may yet appear. A new game first holds every
    /// one the map names; `sim::populate` leaves those still to be unlocked.
    const std::vector<BuildingSite>& sites() const { return sites_; }
    void set_sites(std::vector<BuildingSite> sites) { sites_ = std::move(sites); }

    const std::vector<Decoration>& decorations() const { return decorations_; }
    const std::vector<City>& cities() const { return cities_; }
    const std::vector<SpecialPoint>& special_points() const { return special_points_; }

    /// Gives the market at `index` in `buildings()` its name, from the nearest
    /// city. A name, once given, is not given again.
    void name_market(std::size_t index, int city_reach);

    /// The words the eight compass forms of a city's name are made from, each
    /// with a `[1]` for the city: north first, then clockwise.
    void set_direction_formats(std::array<std::string, 8> formats) {
        direction_formats_ = std::move(formats);
    }

private:
    std::string next_market_name(const PlacedBuilding& market, int city_reach);
    std::string id_;
    std::string name_;
    std::string episode_;
    std::string culture_set_;
    int width_ = 0;
    int height_ = 0;
    std::vector<TerrainType> terrain_;  // row-major, width_ * height_
    std::vector<std::uint8_t> heightmap_;  // row-major, width_ * height_ (raw `mapp.alti` bytes)
    std::vector<std::uint8_t> terr_;       // row-major, width_ * height_ (raw `mapp.terr` bytes)
    std::vector<std::uint8_t> texture_index_;     // row-major, width_ * height_, values 1-13
    std::vector<TileConnectivity> connectivity_;  // row-major, width_ * height_ (seeded from authored mapp.path/mapp.brid)
    std::uint8_t sea_level_ = 0;
    std::vector<MapRegion> regions_;
    std::vector<Decoration> decorations_;
    std::vector<PlacedBuilding> buildings_;
    std::vector<City> cities_;
    std::vector<std::string> spare_city_names_;
    std::size_t spare_names_taken_ = 0;
    // City and form (-1 its plain name, 0-7 a compass form) already in use.
    std::set<std::pair<std::size_t, int>> names_taken_;
    std::array<std::string, 8> direction_formats_;
    std::vector<SpecialPoint> special_points_;
    std::vector<BuildingSite> sites_;
};

}  // namespace opente::world
