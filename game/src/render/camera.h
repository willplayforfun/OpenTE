#pragma once

// Camera: pan/zoom state for the world viewport. See spec/rendering.md "Camera". 
// Per-viewport state, not part of World/Region.

#include <cmath>

#include "render/iso.h"

namespace opente::render {

struct Camera {
    /// Top-left of the viewport, in world pixel space.
    Vec2 world_pixel_offset;

    /// Zoom factor; clamped to `[kMinZoom, kMaxZoom]` by `set_zoom`.
    float zoom = 1.0f;

    static constexpr float kMinZoom = 0.5f;
    static constexpr float kMaxZoom = 2.0f;

    void set_zoom(float new_zoom) {
        zoom = new_zoom < kMinZoom ? kMinZoom : (new_zoom > kMaxZoom ? kMaxZoom : new_zoom);
    }

    /// Where the top corner of a tile is on screen. `altitude` is in `alti` units.
    Vec2 tile_to_screen(float tx, float ty, float altitude) const {
        Vec2 at = tile_to_world(tx, ty);
        at.y -= altitude * kPixelsPerAltiUnit;
        return world_to_screen(at);
    }

    /// Converts a world pixel position to a screen pixel position. The view
    /// moves by whole screen pixels only, so that everything on the map keeps
    /// its place against everything else as it scrolls.
    Vec2 world_to_screen(Vec2 world) const {
        return {world.x * zoom - std::round(world_pixel_offset.x * zoom),
                world.y * zoom - std::round(world_pixel_offset.y * zoom)};
    }
};

}  // namespace opente::render
