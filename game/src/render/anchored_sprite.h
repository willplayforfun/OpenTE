#pragma once

#include <SDL.h>

#include <filesystem>

#include "data/registry.h"
#include "render/camera.h"
#include "render/texture.h"

namespace opente::render {

/// A sprite that stands on a tile. The anchor is the offset, in map pixels, from
/// the tile's top corner to the sprite's top-left pixel.
struct AnchoredSprite {
    Texture texture;
    float anchor_x = 0.0f;
    float anchor_y = 0.0f;
};

AnchoredSprite load_anchored_sprite(SDL_Renderer* renderer,
                                    const std::filesystem::path& game_data_dir,
                                    const data::SpriteEntry& entry);

/// Draws `sprite` on tile (tx, ty), raised by `altitude` (as from
/// `TerrainRenderer::sample_height`). `offset` is in map pixels.
void draw_anchored(SDL_Renderer* renderer, const Camera& camera, const AnchoredSprite& sprite,
                   float tx, float ty, float altitude, SDL_Point offset = {0, 0});

}  // namespace opente::render
