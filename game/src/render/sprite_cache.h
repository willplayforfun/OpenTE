#pragma once

#include <SDL.h>

#include <map>
#include <string>

#include "data/registry.h"
#include "render/texture.h"

namespace opente::render {

/// Lazily loaded interface (`ui.*`) and unit (`unit.*`) sprites, by id.
class SpriteCache {
public:
    SpriteCache(SDL_Renderer* renderer, const data::DataRegistry& registry);
    /// Null if the manifest has no such sprite or it failed to load.
    const Texture* get(const std::string& id);
    /// The sprite's manifest entry; null if there is none.
    const data::SpriteEntry* entry(const std::string& id) const;

private:
    SDL_Renderer* renderer_;
    const data::DataRegistry* registry_;
    std::map<std::string, const data::SpriteEntry*> entries_;
    std::map<std::string, Texture> textures_;
};

}  // namespace opente::render
