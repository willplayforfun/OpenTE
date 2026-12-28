#pragma once

// Terrain pages: the kind of ground a tile shows, which decides what may walk
// on it or stand there.

namespace opente::world {

inline constexpr int kDeepSeaPage = 1;
inline constexpr int kOpenSeaPage = 2;
inline constexpr int kBuiltGroundPage = 9;     // laid under most buildings
inline constexpr int kResourceGroundPage = 10;  // laid under some farms and mines

constexpr bool is_sea_page(int page) { return page == kDeepSeaPage || page == kOpenSeaPage; }

/// Level ground, to walk and build on.
constexpr bool is_level_page(int page) {
    return (page >= 4 && page <= 6) || page == kBuiltGroundPage || page == kResourceGroundPage;
}

/// Desert takes paths, but no buildings or travellers off a path.
constexpr bool is_desert_page(int page) { return page == 12 || page == 13; }

}  // namespace opente::world
