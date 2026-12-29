#pragma once

// Measuring, wrapping and drawing text in the interface.

#include <SDL.h>

#include <string>
#include <vector>

#include "render/font_cache.h"
#include "ui/widget.h"

namespace opente::ui {

/// The height of a line of text: the whole font cell, which is taller than
/// BitmapFont::line_height().
int cell_height(const render::BitmapFont& font);

/// One line of text vertically centred in `box`, over a black drop shadow
/// `shadow` px down and right.
void draw_line(SDL_Renderer* renderer, render::BitmapFont* font,
               const std::string& text, const Rect& box, SDL_Color color,
               bool center, int shadow);

/// As draw_line, cut off at the edges of `box`, within any clipping in force.
void draw_clipped_line(SDL_Renderer* renderer, render::BitmapFont* font,
                       const std::string& text, const Rect& box, SDL_Color color,
                       bool center, int shadow);

/// The face at the largest size from `size` down to 8 in which `text` is no
/// wider than `width`; 8 if none is.
render::BitmapFont* fit_width(render::FontCache& fonts, const char* face, int size,
                              const std::string& text, int width);

/// Word-wraps `text` (which may contain '\n') to `width` pixels.
std::vector<std::string> wrap_text(const render::BitmapFont& font,
                                   const std::string& text, int width);

/// Shadowed paragraph starting at the top of `box`.
void draw_paragraph(SDL_Renderer* renderer, render::BitmapFont* font,
                    const std::string& text, const Rect& box, SDL_Color color,
                    int shadow);

/// Sets lines one under another from the top of `box`, or if `middle` centred up
/// and down in it, and calls `draw(line, its box)` for each.
template <class Draw>
void stack_lines(const render::BitmapFont& font, const std::vector<std::string>& lines,
                 const Rect& box, bool middle, Draw draw) {
    const int height = cell_height(font);
    int y = box.y;
    if (middle) y += (box.h - height * static_cast<int>(lines.size())) / 2;
    for (const std::string& line : lines) {
        draw(line, Rect{box.x, y, box.w, height});
        y += height;
    }
}

/// The largest of clea 12, 11 and 10 in which `text`, wrapped to `width`, is no
/// taller than `height`; clea 10 if none is.
render::BitmapFont* fit_font(render::FontCache& fonts, const std::string& text,
                             int width, int height);

/// Halves the brightness of what is behind a panel.
void dim(SDL_Renderer* renderer, const Rect& box);

/// Replaces the first `token` in `text`.
void replace_token(std::string& text, const std::string& token,
                   const std::string& value);

/// `text` with `values[N - 1]` in place of each placeholder numbered N, whatever
/// it calls it: "[1]", "[1 name]" or "[1:name]".
std::string fill_placeholders(const std::string& text, const std::vector<std::string>& values);

}  // namespace opente::ui
