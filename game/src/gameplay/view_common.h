#pragma once

// Text and sprite helpers shared by the screens, windows and dialogs.

#include <SDL.h>

#include <map>
#include <string>
#include <vector>

#include "data/registry.h"
#include "render/font_cache.h"
#include "render/texture.h"
#include "ui/widget.h"

namespace opente::gameplay {

/// Lazily loaded UI sprites (`ui.*`), by id.
class SpriteCache {
public:
    SpriteCache(SDL_Renderer* renderer, const data::DataRegistry& registry);
    /// Null if the manifest has no such sprite or it failed to load.
    const render::Texture* get(const std::string& id);
    /// The sprite's manifest entry; null if there is none.
    const data::SpriteEntry* entry(const std::string& id) const;

private:
    SDL_Renderer* renderer_;
    const data::DataRegistry* registry_;
    std::map<std::string, const data::SpriteEntry*> entries_;
    std::map<std::string, render::Texture> textures_;
};

/// The height of a line of text: the whole font cell, which is taller than
/// BitmapFont::line_height().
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

/// The largest of clea 12, 11 and 10 in which `text`, wrapped to `width`, is no
/// taller than `height`; clea 10 if none is.
render::BitmapFont* fit_font(render::FontCache& fonts, const std::string& text,
                             int width, int height);

/// Halves the brightness of what is behind a panel.
void dim(SDL_Renderer* renderer, const ui::Rect& box);

/// Replaces the first `token` in `text`.
void replace_token(std::string& text, const std::string& token,
                   const std::string& value);

}  // namespace opente::gameplay
