#pragma once

// Drawing helpers shared by the Region Map and Episode Map views.

#include <SDL.h>

#include <map>
#include <string>
#include <vector>

#include "data/registry.h"
#include "render/font_cache.h"
#include "render/texture.h"
#include "ui/widget.h"

namespace opente::gameplay {

/// Lazily loaded manifest sprites, by id.
class SpriteCache {
public:
    SpriteCache(SDL_Renderer* renderer, const data::DataRegistry& registry);
    /// Null if the manifest has no such sprite or it failed to load.
    const render::Texture* get(const std::string& id);

private:
    SDL_Renderer* renderer_;
    const data::DataRegistry* registry_;
    std::map<std::string, std::string> files_;
    std::map<std::string, render::Texture> textures_;
};

/// The height the original gives a line of text: the whole font cell. It is
/// taller than BitmapFont::line_height().
int cell_height(const render::BitmapFont& font);

/// One line of text vertically centred in `box`, over a black drop shadow
/// `shadow` px down and right (the widget's style string, e.g. "T0,2T").
void draw_line(SDL_Renderer* renderer, render::BitmapFont* font,
               const std::string& text, const ui::Rect& box, SDL_Color color,
               bool center, int shadow);

/// Word-wraps `text` (which may contain '\n') to `width` pixels.
std::vector<std::string> wrap_text(const render::BitmapFont& font,
                                   const std::string& text, int width);

/// Shadowed paragraph starting at the top of `box`.
void draw_paragraph(SDL_Renderer* renderer, render::BitmapFont* font,
                    const std::string& text, const ui::Rect& box, SDL_Color color,
                    int shadow);

void replace_token(std::string& text, const std::string& token,
                   const std::string& value);

}  // namespace opente::gameplay
