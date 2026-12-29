#include "gameplay/event_icons.h"

#include "gameplay/event_text.h"
#include "ui/sprite_draw.h"

namespace opente::gameplay {

namespace {

constexpr int kCell = 50;
constexpr int kGap = 10;
constexpr int kFromRight = 60;    // of the cells' left edge
constexpr int kFromBottom = 119;  // of the column's lower end
constexpr int kArt = 32;

/// The cell of the event at `index` of `count`, oldest first.
SDL_Rect cell(std::size_t index, std::size_t count, int canvas_w, int canvas_h) {
    const int below = static_cast<int>(count - 1 - index);
    return {canvas_w - kFromRight, canvas_h - kFromBottom - kCell - below * (kCell + kGap),
            kCell, kCell};
}

}  // namespace

void render_event_icons(SDL_Renderer* renderer, render::SpriteCache& sprites,
                        const std::vector<sim::ActiveEvent>& events, int canvas_w,
                        int canvas_h) {
    for (std::size_t i = 0; i < events.size(); ++i) {
        const SDL_Rect box = cell(i, events.size(), canvas_w, canvas_h);
        ui::blit(renderer, sprites, event_icon(events[i].type), box.x + (kCell - kArt) / 2,
                 box.y + (kCell - kArt) / 2);
    }
}

const sim::ActiveEvent* event_icon_at(const std::vector<sim::ActiveEvent>& events,
                                      int canvas_w, int canvas_h, SDL_Point point) {
    for (std::size_t i = 0; i < events.size(); ++i) {
        const SDL_Rect box = cell(i, events.size(), canvas_w, canvas_h);
        if (SDL_PointInRect(&point, &box)) return &events[i];
    }
    return nullptr;
}

}  // namespace opente::gameplay
