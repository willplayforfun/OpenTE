#pragma once

// The icons of the running events: a column above the bottom right corner that
// grows upwards, the newest at the bottom.

#include <SDL.h>

#include <vector>

#include "render/sprite_cache.h"
#include "sim/events.h"

namespace opente::gameplay {

/// Draws an icon for each event on a UI canvas of the given size.
void render_event_icons(SDL_Renderer* renderer, render::SpriteCache& sprites,
                        const std::vector<sim::ActiveEvent>& events, int canvas_w,
                        int canvas_h);
/// The event whose icon is at a point of that canvas, or null.
const sim::ActiveEvent* event_icon_at(const std::vector<sim::ActiveEvent>& events,
                                      int canvas_w, int canvas_h, SDL_Point point);

}  // namespace opente::gameplay
