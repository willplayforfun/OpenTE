#include "ui/episode_list.h"

#include <algorithm>

#include "ui/menu_widgets.h"
#include "ui/palette.h"

namespace opente::ui {

ScrollList episode_list(const Rect& up_arrow) {
    return ScrollList({640, 100, 369, 528}, 66, up_arrow, {786, 641, 76, 26});
}

void sort_by_list_order(const data::DataRegistry& registry, std::vector<std::string>& ids) {
    std::stable_sort(ids.begin(), ids.end(), [&](const std::string& a, const std::string& b) {
        return registry.episodes().at(a).list_order < registry.episodes().at(b).list_order;
    });
}

void draw_episode_row(SDL_Renderer* renderer, render::FontCache& fonts,
                      const data::Episode& episode, const Rect& row) {
    draw_aligned_line(renderer, fonts.get("seri", 14), episode.name,
                      {row.x + 8, row.y + 9, 337, 20}, kMenuGold, TextAlign::Centre);
    draw_aligned_line(renderer, fonts.get("sans", 10), episode.desc,
                      {row.x + 8, row.y + 30, 337, 20}, kMenuGold, TextAlign::Centre);
}

}  // namespace opente::ui
