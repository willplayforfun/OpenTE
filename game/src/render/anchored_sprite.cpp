#include "render/anchored_sprite.h"

namespace opente::render {

AnchoredSprite load_anchored_sprite(SDL_Renderer* renderer,
                                    const std::filesystem::path& game_data_dir,
                                    const data::SpriteEntry& entry) {
    return {Texture::load(renderer, game_data_dir / entry.file),
            static_cast<float>(entry.anchor_x), static_cast<float>(entry.anchor_y)};
}

AnchoredSpriteCache::AnchoredSpriteCache(SDL_Renderer* renderer,
                                         const data::DataRegistry& registry)
    : renderer_(renderer), registry_(&registry) {
    for (const data::SpriteEntry& entry : registry.manifest().sprites)
        entries_.emplace(entry.id, &entry);
}

const AnchoredSprite* AnchoredSpriteCache::get(const std::string& id) {
    const auto [it, added] = sprites_.try_emplace(id);
    if (added)
        if (const auto entry = entries_.find(id); entry != entries_.end())
            it->second =
                load_anchored_sprite(renderer_, registry_->game_data_dir(), *entry->second);
    return it->second.texture.valid() ? &it->second : nullptr;
}

void draw_anchored(SDL_Renderer* renderer, const Camera& camera, const AnchoredSprite& sprite,
                   float tx, float ty, float altitude, SDL_Point offset) {
    const Vec2 at = camera.tile_to_screen(tx, ty, altitude);
    const SDL_FRect dest{at.x + (sprite.anchor_x + offset.x) * camera.zoom,
                         at.y + (sprite.anchor_y + offset.y) * camera.zoom,
                         sprite.texture.width() * camera.zoom,
                         sprite.texture.height() * camera.zoom};
    SDL_RenderCopyF(renderer, sprite.texture.handle(), nullptr, &dest);
}

}  // namespace opente::render
