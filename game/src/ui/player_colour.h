#pragma once

#include <SDL.h>

#include <array>
#include <string>

#include "data/registry.h"

namespace opente::ui {

/// The colour of the families that play in colour `colour`, numbered from 1.
inline SDL_Color player_colour(const data::DataRegistry& registry, int colour) {
    const std::array<int, 3> rgb = registry.map_color("pla" + std::to_string(colour));
    return {static_cast<Uint8>(rgb[0]), static_cast<Uint8>(rgb[1]), static_cast<Uint8>(rgb[2]),
            255};
}

}  // namespace opente::ui
