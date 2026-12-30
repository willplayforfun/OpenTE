#pragma once

// The list of the menu screens: rows of one height, the selected one boxed, and
// an arrow above and below while there is more that way.

#include <SDL.h>

#include <functional>

#include "render/sprite_cache.h"
#include "ui/widget.h"

namespace opente::ui {

class ScrollList {
public:
    ScrollList(const Rect& box, int row_height, const Rect& up, const Rect& down)
        : box_(box), row_height_(row_height), up_(up), down_(down) {}

    void set_count(int count);
    int count() const { return count_; }
    int selected() const { return selected_; }  // -1 for none
    void select(int index) { selected_ = index; }

    /// Moves by `by` rows, as far as there are any.
    void scroll(int by);
    /// Whether there are rows above (`by` < 0) or below to be scrolled to.
    bool can_scroll(int by) const;
    /// Scrolls a row to the middle, as near as the ends allow.
    void reveal(int index);

    /// Whether a point is on the arrow that is there.
    bool on_up(int x, int y) const { return can_scroll(-1) && up_.contains(x, y); }
    bool on_down(int x, int y) const { return can_scroll(1) && down_.contains(x, y); }
    /// The row at a point, -1 if none.
    int row_at(int x, int y) const;

    /// `draw_row` fills in each row in sight.
    void render(SDL_Renderer* renderer, render::SpriteCache& sprites, bool up_held,
                bool down_held,
                const std::function<void(int index, const Rect& row)>& draw_row) const;

private:
    int rows() const { return box_.h / row_height_; }  // how many are in sight
    int last_first_row() const;

    Rect box_;
    int row_height_;
    Rect up_, down_;
    int count_ = 0;
    int first_row_ = 0;
    int selected_ = -1;
};

}  // namespace opente::ui
