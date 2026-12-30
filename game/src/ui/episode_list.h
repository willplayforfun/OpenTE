#pragma once

// The list of episodes down the right of the New Game and High Scores screens.

#include <SDL.h>

#include <string>
#include <vector>

#include "data/registry.h"
#include "render/font_cache.h"
#include "ui/scroll_list.h"

namespace opente::ui {

/// An empty list in its place. The two screens set their up arrow differently.
ScrollList episode_list(const Rect& up_arrow);

/// Puts episode ids in the order the list shows them.
void sort_by_list_order(const data::DataRegistry& registry, std::vector<std::string>& ids);

/// An episode's name and description, in its row.
void draw_episode_row(SDL_Renderer* renderer, render::FontCache& fonts,
                      const data::Episode& episode, const Rect& row);

}  // namespace opente::ui
