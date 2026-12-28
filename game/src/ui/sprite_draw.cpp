#include "ui/sprite_draw.h"

#include <algorithm>

namespace opente::ui {

void blit(SDL_Renderer* renderer, render::SpriteCache& sprites, const std::string& id, int x,
          int y, int w) {
    const render::Texture* texture = sprites.get(id);
    if (!texture) return;
    const SDL_Rect src{0, 0, w > 0 ? std::min(w, texture->width()) : texture->width(),
                       texture->height()};
    const SDL_Rect dst{x, y, src.w, src.h};
    SDL_RenderCopy(renderer, texture->handle(), &src, &dst);
}

void blit_frame(SDL_Renderer* renderer, render::SpriteCache& sprites, const std::string& id,
                int frame, const Rect& box) {
    const render::Texture* texture = sprites.get(id);
    if (!texture) return;
    const SDL_Rect src{frame * box.w, 0, box.w, box.h};
    const SDL_Rect dst = box.to_sdl();
    SDL_RenderCopy(renderer, texture->handle(), &src, &dst);
}

std::string commodity_icon(const render::SpriteCache& sprites, const std::string& commodity) {
    const std::string icon = "ui.d_ui.comm." + commodity;
    return sprites.entry(icon) ? icon : "ui.d_ui.comm._unk";
}

}  // namespace opente::ui
