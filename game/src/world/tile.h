#pragma once

// Tiles, map positions and the eight directions between tiles.

namespace opente::world {

struct Tile {
    int x = 0;
    int y = 0;
    bool operator==(const Tile&) const = default;
};

/// A map position in tiles; tile (i, j) covers [i, i+1).
struct Point {
    double x = 0;
    double y = 0;
};

inline Tile tile_of(double x, double y) { return {static_cast<int>(x), static_cast<int>(y)}; }

// Directions are numbered 0..7 = NW, N, NE, E, SE, S, SW, W. The step in
// direction `dir` is (kDx[dir], kDy[dir]).
inline constexpr int kDx[8] = {-1, 0, 1, 1, 1, 0, -1, -1};
inline constexpr int kDy[8] = {-1, -1, -1, 0, 1, 1, 1, 0};

constexpr bool is_cardinal(int dir) { return dir % 2 == 1; }
constexpr int opposite(int dir) { return (dir + 4) & 7; }

}  // namespace opente::world
