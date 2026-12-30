#pragma once

// What the menu screens are drawn from: text buttons, boxes and the stone panel.

#include <SDL.h>

#include <string>

#include "data/registry.h"
#include "render/font.h"
#include "render/texture.h"
#include "ui/widget.h"

namespace opente::ui {

/// The edge of an empty tick box or other field.
inline constexpr SDL_Color kBoxEdge = {96, 82, 56, 255};

enum class TextAlign { Left, Centre, Right };

/// One line of text against the left, middle or right of `box`, shadowed 2px.
/// Nothing is drawn without a font.
void draw_aligned_line(SDL_Renderer* renderer, render::BitmapFont* font, const std::string& text,
                       const Rect& box, SDL_Color color, TextAlign align);

/// A button that is only its words: gold, white under the mouse, and shifted a
/// pixel while pressed.
void draw_text_button(SDL_Renderer* renderer, render::BitmapFont* font, const std::string& label,
                      const Rect& box, TextAlign align, bool hovered, bool pressed);

/// The edge of a box, `thickness` pixels in from its sides.
void draw_outline(SDL_Renderer* renderer, const Rect& box, SDL_Color color, int thickness = 1);

/// A black box with an edge.
void draw_well(SDL_Renderer* renderer, const Rect& box, SDL_Color edge, int thickness = 1);

/// The art the stone panel is made of.
render::Texture load_stone(SDL_Renderer* renderer, const data::DataRegistry& registry);

/// The stone panel, stretched to `box` by repeating its middle.
void draw_stone_panel(SDL_Renderer* renderer, const render::Texture& stone, const Rect& box);

}  // namespace opente::ui
