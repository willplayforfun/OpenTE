#pragma once

// Drawing interface sprites by id. A sprite that is missing is not drawn.

#include <SDL.h>

#include <string>

#include "render/sprite_cache.h"
#include "ui/widget.h"

namespace opente::ui {

/// The first `w` pixels of a sprite (all of it if `w` is 0) at its own size, its
/// corner at (x, y).
void blit(SDL_Renderer* renderer, render::SpriteCache& sprites, const std::string& id, int x,
          int y, int w = 0);

/// One frame of a sheet whose frames stand side by side, each the size of `box`.
/// A button's frame 0 is the normal one and frame 1 the pressed one.
void blit_frame(SDL_Renderer* renderer, render::SpriteCache& sprites, const std::string& id,
                int frame, const Rect& box);

/// The sprite id of a commodity's icon, or of the stand-in if it has none.
std::string commodity_icon(const render::SpriteCache& sprites, const std::string& commodity);

}  // namespace opente::ui
