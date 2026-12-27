#include "world/region.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <stdexcept>

namespace opente::world {

namespace {

/// Decodes standard base64 (RFC 4648, with '=' padding) to raw bytes.
std::vector<std::uint8_t> base64_decode(const std::string& input) {
    static constexpr std::array<int, 256> table = [] {
        std::array<int, 256> t{};
        t.fill(-1);
        const char* alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        for (int i = 0; i < 64; ++i) {
            t[static_cast<unsigned char>(alphabet[i])] = i;
        }
        return t;
    }();

    std::vector<std::uint8_t> out;
    out.reserve(input.size() / 4 * 3);

    int buffer = 0;
    int bits = 0;
    for (char c : input) {
        if (c == '=' || c == '\n' || c == '\r') {
            continue;
        }
        const int value = table[static_cast<unsigned char>(c)];
        if (value < 0) {
            continue;
        }
        buffer = (buffer << 6) | value;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back(static_cast<std::uint8_t>((buffer >> bits) & 0xFF));
        }
    }
    return out;
}

/// Decodes the "base64-rle" format defined by
/// `tools/extractor/maps/region.py`'s `_encode_terrain_rle`: a flat sequence
/// of `(type_byte: uint8, run_length: uint16 LE)` pairs covering the
/// row-major `width*height` grid. Used by both `terrain.data` and
/// `texture_index.data`.
std::vector<std::uint8_t> decode_byte_rle(const std::string& base64_data, int width, int height) {
    const std::vector<std::uint8_t> bytes = base64_decode(base64_data);
    const std::size_t total = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);

    std::vector<std::uint8_t> out;
    out.reserve(total);

    for (std::size_t i = 0; i + 3 <= bytes.size() && out.size() < total; i += 3) {
        const std::uint8_t value = bytes[i];
        const int run = bytes[i + 1] | (bytes[i + 2] << 8);
        const std::size_t count = std::min<std::size_t>(static_cast<std::size_t>(run), total - out.size());
        out.insert(out.end(), count, value);
    }

    if (out.size() != total) {
        throw std::runtime_error("decoded RLE grid size (" + std::to_string(out.size()) +
                                  ") != width*height (" + std::to_string(total) + ")");
    }
    return out;
}

std::vector<TerrainType> decode_terrain_rle(const std::string& base64_data, int width, int height) {
    const std::vector<std::uint8_t> bytes = decode_byte_rle(base64_data, width, height);
    std::vector<TerrainType> terrain;
    terrain.reserve(bytes.size());
    for (std::uint8_t b : bytes) {
        terrain.push_back(static_cast<TerrainType>(b));
    }
    return terrain;
}

/// Decodes `texture_index.data`, clamping to the valid
/// `terrain_textures.json` index range `[1, 13]`. Returns an all-`1` grid if
/// `base64_data` is empty (older extracted maps without this field).
std::vector<std::uint8_t> decode_texture_index_rle(const std::string& base64_data, int width, int height) {
    const std::size_t total = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    if (base64_data.empty()) {
        return std::vector<std::uint8_t>(total, 1);
    }
    std::vector<std::uint8_t> indices = decode_byte_rle(base64_data, width, height);
    for (std::uint8_t& index : indices) {
        index = static_cast<std::uint8_t>(std::clamp<int>(index, 1, 13));
    }
    return indices;
}

/// Decodes the `connectivity.data` "base64-rle6" format defined by
/// `tools/extractor/maps/region.py`: a flat sequence of
/// `(tile: 6 bytes, run_length: uint16 LE)` pairs, the 6 bytes matching
/// `TileConnectivity` (trail/road/rail/canal/bridge/bridge_aux).
/// Returns an all-default grid (`bridge == 0xff`, no networks) if `base64_data`
/// is empty -- older extracted maps without this field.
std::vector<TileConnectivity> decode_connectivity_rle(const std::string& base64_data, int width, int height) {
    const std::size_t total = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    if (base64_data.empty()) {
        return std::vector<TileConnectivity>(total, TileConnectivity{});
    }

    const std::vector<std::uint8_t> bytes = base64_decode(base64_data);
    std::vector<TileConnectivity> out;
    out.reserve(total);

    for (std::size_t i = 0; i + 8 <= bytes.size() && out.size() < total; i += 8) {
        TileConnectivity conn;
        conn.trail      = bytes[i + 0];
        conn.road       = bytes[i + 1];
        conn.rail       = bytes[i + 2];
        conn.canal      = bytes[i + 3];
        conn.bridge     = bytes[i + 4];
        conn.bridge_aux = bytes[i + 5];
        const int run = bytes[i + 6] | (bytes[i + 7] << 8);
        const std::size_t count = std::min<std::size_t>(static_cast<std::size_t>(run), total - out.size());
        out.insert(out.end(), count, conn);
    }

    if (out.size() != total) {
        throw std::runtime_error("decoded connectivity grid size (" + std::to_string(out.size()) +
                                  ") != width*height (" + std::to_string(total) + ")");
    }
    return out;
}

/// Decodes the `heightmap.data` "raw-base64" format defined by
/// `tools/extractor/maps/region.py`: the row-major `mapp.alti` byte grid,
/// base64-encoded verbatim. Returns an all-zero grid if `base64_data` is empty.
std::vector<std::uint8_t> decode_heightmap(const std::string& base64_data, int width, int height) {
    const std::size_t total = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    if (base64_data.empty()) {
        return std::vector<std::uint8_t>(total, 0);
    }

    std::vector<std::uint8_t> heights = base64_decode(base64_data);
    if (heights.size() != total) {
        throw std::runtime_error("decoded heightmap grid size (" + std::to_string(heights.size()) +
                                  ") != width*height (" + std::to_string(total) + ")");
    }
    return heights;
}

}  // namespace

Region Region::load(const std::filesystem::path& path) {
    std::ifstream file(path);
    if (!file) {
        throw std::runtime_error("could not open '" + path.string() + "'");
    }
    nlohmann::json j;
    file >> j;
    const MapFile map = j.get<MapFile>();

    Region region;
    region.id_ = map.id;
    region.name_ = map.name;
    region.episode_ = map.episode;
    region.culture_set_ = map.culture_set;
    region.width_ = map.width;
    region.height_ = map.height;
    region.terrain_ = decode_terrain_rle(map.terrain.data, map.width, map.height);
    region.heightmap_ = decode_heightmap(map.heightmap.data, map.width, map.height);
    // Same raw-base64 format as the heightmap.
    if (map.terrain_raw.data.empty()) {
        throw std::runtime_error("'" + path.string() +
                                 "' has no terrain_raw -- re-run the extractor");
    }
    region.terr_ = decode_heightmap(map.terrain_raw.data, map.width, map.height);
    region.texture_index_ = decode_texture_index_rle(map.texture_index.data, map.width, map.height);
    region.connectivity_ = decode_connectivity_rle(map.connectivity.data, map.width, map.height);
    region.sea_level_ = region.heightmap_.empty()
                             ? 0
                             : *std::min_element(region.heightmap_.begin(), region.heightmap_.end());
    region.regions_ = map.regions;
    region.decorations_ = map.decorations;
    region.cities_ = map.cities;
    region.spare_city_names_ = map.spare_city_names;
    region.special_points_ = map.special_points;
    region.sites_ = map.sites;
    return region;
}

void Region::set_connectivity(const std::unordered_map<int, TileConnectivity>& tiles)
{
    for (const auto& [key, conn] : tiles)
        connectivity_[static_cast<std::size_t>(key)] = conn;
}

void Region::clear_decorations(int tx, int ty) {
    std::erase_if(decorations_, [&](const Decoration& d) {
        return static_cast<int>(d.x) == tx && static_cast<int>(d.y) == ty;
    });
}

void Region::name_market(std::size_t index, int city_reach) {
    buildings_[index].name = next_market_name(buildings_[index], city_reach);
}

/// In order of preference: the nearest city's own name, if it is within
/// `city_reach`; its compass form for where the market lies; a second form next
/// to that one; the next spare name of the region.
std::string Region::next_market_name(const PlacedBuilding& market, int city_reach) {
    // Positions are the centres of the footprints; a city's is one tile.
    const double market_x = market.x + market.width / 2.0;
    const double market_y = market.y + market.height / 2.0;

    std::size_t nearest = cities_.size();
    double best = 0;
    for (std::size_t i = 0; i < cities_.size(); ++i) {
        const double away = std::hypot(cities_[i].x + 0.5 - market_x, cities_[i].y + 0.5 - market_y);
        if (nearest == cities_.size() || away < best) {
            nearest = i;
            best = away;
        }
    }

    if (nearest < cities_.size()) {
        const City& city = cities_[nearest];
        const auto take = [&](int form) { return names_taken_.insert({nearest, form}).second; };
        const auto named = [&](int form) {
            if (form < 0) return city.name;
            std::string name = direction_formats_[static_cast<std::size_t>(form)];
            const std::size_t at = name.find("[1]");
            return at == std::string::npos ? city.name : name.replace(at, 3, city.name);
        };

        if (static_cast<int>(best) <= city_reach && take(-1)) return city.name;

        // The compass form, 0 (north) to 7 clockwise, or -1 on the city's tile.
        // North on screen is towards lower x and y.
        const int mx = static_cast<int>(market_x), my = static_cast<int>(market_y);
        const int cx = static_cast<int>(city.x + 0.5), cy = static_cast<int>(city.y + 0.5);
        int form = -1;
        if (mx > cx) form = my > cy ? 4 : my == cy ? 3 : 2;
        else if (mx < cx) form = my > cy ? 6 : my == cy ? 7 : 0;
        else if (my != cy) form = my > cy ? 5 : 1;
        if (form < 0) {
            if (take(-1)) return city.name;
        } else {
            if (take(form)) return named(form);
            // The second choice: the neighbour the market leans towards.
            const int a = (cx - mx) - (cy - my);
            const int b = (cx - mx) + (cy - my);
            const bool along = std::abs(b) <= std::abs(a);
            const int second[8] = {a >= 0 ? 7 : 1, along ? 2 : 0, b >= 0 ? 1 : 3,
                                   along ? 2 : 4,  a >= 0 ? 5 : 3, along ? 6 : 4,
                                   b >= 0 ? 7 : 5, along ? 6 : 0};
            if (take(second[form])) return named(second[form]);
        }
    }

    if (spare_names_taken_ < spare_city_names_.size())
        return spare_city_names_[spare_names_taken_++];
    const auto markets = std::count_if(buildings_.begin(), buildings_.end(),
                                       [](const PlacedBuilding& b) { return b.radius != 0; });
    return "** MARKET " + std::to_string(markets) + " **";
}

}  // namespace opente::world
