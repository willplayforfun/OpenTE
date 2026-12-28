#include "render/sprite_cache.h"

namespace opente::render {

SpriteCache::SpriteCache(SDL_Renderer* renderer, const data::DataRegistry& registry)
    : renderer_(renderer), registry_(&registry) {
    for (const data::SpriteEntry& s : registry.manifest().sprites)
        if (s.id.rfind("ui.", 0) == 0 || s.id.rfind("unit.", 0) == 0) entries_[s.id] = &s;
}

const data::SpriteEntry* SpriteCache::entry(const std::string& id) const {
    const auto it = entries_.find(id);
    return it != entries_.end() ? it->second : nullptr;
}

const Texture* SpriteCache::get(const std::string& id) {
    auto it = textures_.find(id);
    if (it == textures_.end()) {
        const data::SpriteEntry* sprite = entry(id);
        if (!sprite) return nullptr;
        it = textures_.emplace(id, Texture::load(
                 renderer_, registry_->game_data_dir() / sprite->file)).first;
    }
    return it->second.valid() ? &it->second : nullptr;
}

}  // namespace opente::render
