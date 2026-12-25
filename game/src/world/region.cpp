#include <cstdlib>

#include "world/region.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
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
    region.texture_index_ = decode_texture_index_rle(map.texture_index.data, map.width, map.height);
    region.connectivity_ = decode_connectivity_rle(map.connectivity.data, map.width, map.height);
    region.sea_level_ = region.heightmap_.empty()
                             ? 0
                             : *std::min_element(region.heightmap_.begin(), region.heightmap_.end());
    region.regions_ = map.regions;
    region.decorations_ = map.decorations;
    region.cities_ = map.cities;
    region.special_points_ = map.special_points;
    return region;
}

std::unordered_map<int, TileConnectivity> rasterize_path(
    const std::vector<std::pair<int,int>>& points, const std::string& path_type,
    int map_w, int map_h)
{
    // Direction bits for a one-tile step (dx, dy), matching the connectivity
    // byte encoding (see TileConnectivity): cardinals 0x02=N, 0x08=E, 0x20=S,
    // 0x80=W; a diagonal step contributes its diagonal bit PLUS both flanking
    // cardinals (the canal-key encoding, e.g. NE = 0x04|0x02|0x08 = 0x0e).
    // The opposite direction is dir_bits(-dx, -dy).
    auto dir_bits = [](int dx, int dy) -> std::uint8_t {
        std::uint8_t b = 0;
        if (dy < 0) b |= 0x02;
        if (dx > 0) b |= 0x08;
        if (dy > 0) b |= 0x20;
        if (dx < 0) b |= 0x80;
        if (dx != 0 && dy != 0) {
            if (dx > 0) b |= (dy < 0) ? 0x04 : 0x10;  // NE : SE
            else        b |= (dy < 0) ? 0x01 : 0x40;  // NW : SW
        }
        return b;
    };

    struct Seg { int x0, y0, x1, y1; };
    std::vector<Seg> segments;
    for (std::size_t i = 1; i < points.size(); ++i)
        segments.push_back({points[i-1].first, points[i-1].second,
                            points[i].first,   points[i].second});

    // Build per-tile connectivity by rasterizing each segment. Trails, roads,
    // and rails are cardinal-only networks (the EXE's code-builder never reads
    // their diagonal bits, confirmed against authored mapp.path data), so
    // their segments step ONE axis per tile -- a diagonal drag becomes a
    // staircase of corner tiles. Canals are 8-directional and may step
    // diagonally, producing true diagonal channel cells.
    // key = ty * map_w + tx
    std::unordered_map<int, TileConnectivity> tile_conns;

    auto apply_bits_to = [&](int tx, int ty, std::uint8_t bits) {
        if (tx < 0 || tx >= map_w || ty < 0 || ty >= map_h) return;
        TileConnectivity& c = tile_conns[ty * map_w + tx];
        if      (path_type == "trai") { c.trail |= bits; }
        else if (path_type == "road") { c.road  |= bits; }
        else if (path_type == "cana") { c.canal |= bits; }
        else if (path_type == "rail") { c.rail  |= bits; }
    };

    const bool diagonal_steps = (path_type == "cana");

    for (const Seg& seg : segments) {
        int x = seg.x0, y = seg.y0, px = -1, py = -1;
        while (true) {
            if (px != -1) {
                const int dx = x - px;
                const int dy = y - py;
                apply_bits_to(px, py, dir_bits(dx, dy));
                apply_bits_to(x, y, dir_bits(-dx, -dy));
                if (dx != 0 && dy != 0) {
                    // A diagonal step also writes the two tiles flanking the
                    // shared corner, each with a 3-bit fan on the PERPENDICULAR
                    // diagonal pointing at the other flank -- so flanks render
                    // diagonal end-cap cells that widen the channel, not corner
                    // bends. Decoded byte-exact from the original's pathway
                    // applier (EXE 0x4997eb-0x499877 and 0x49996f: flank fans
                    // {d+1,d+2,d+3} and {d+5,d+6,d+7} around step direction d).
                    apply_bits_to(px + dx, py, dir_bits(-dx, dy));
                    apply_bits_to(px, py + dy, dir_bits(dx, -dy));
                }
            }
            px = x; py = y;
            if (x == seg.x1 && y == seg.y1) break;
            if (diagonal_steps && x != seg.x1 && y != seg.y1) {
                // Canal: step both axes while both differ (45-degree run).
                x += (seg.x1 > x) ? 1 : -1;
                y += (seg.y1 > y) ? 1 : -1;
            } else if (std::abs(seg.x1 - x) >= std::abs(seg.y1 - y) && x != seg.x1) {
                x += (seg.x1 > x) ? 1 : -1;
            } else {
                y += (seg.y1 > y) ? 1 : -1;
            }
        }
    }

    return tile_conns;
}

void Region::add_path(const std::vector<std::pair<int,int>>& points,
                      const std::string& path_type)
{
    for (const auto& [key, add] : rasterize_path(points, path_type, width_, height_)) {
        TileConnectivity& c = connectivity_[static_cast<std::size_t>(key)];
        c.trail |= add.trail;
        c.road  |= add.road;
        c.rail  |= add.rail;
        c.canal |= add.canal;
    }
}

}  // namespace opente::world
