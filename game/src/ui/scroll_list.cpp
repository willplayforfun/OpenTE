#include "ui/scroll_list.h"

#include <algorithm>

#include "ui/menu_widgets.h"
#include "ui/palette.h"
#include "ui/sprite_draw.h"

namespace opente::ui {

void ScrollList::set_count(int count) {
    count_ = count;
    scroll(0);
}

int ScrollList::last_first_row() const { return std::max(count_ - rows(), 0); }

void ScrollList::scroll(int by) {
    first_row_ = std::clamp(first_row_ + by, 0, last_first_row());
}

bool ScrollList::can_scroll(int by) const {
    return by < 0 ? first_row_ > 0 : first_row_ < last_first_row();
}

void ScrollList::reveal(int index) {
    first_row_ = std::clamp(index - rows() / 2, 0, last_first_row());
}

int ScrollList::row_at(int x, int y) const {
    if (!box_.contains(x, y)) return -1;
    const int row = (y - box_.y) / row_height_;
    return row < rows() && first_row_ + row < count_ ? first_row_ + row : -1;
}

void ScrollList::render(
    SDL_Renderer* renderer, render::SpriteCache& sprites, bool up_held, bool down_held,
    const std::function<void(int index, const Rect& row)>& draw_row) const {
    for (int i = first_row_; i < std::min(first_row_ + rows(), count_); ++i) {
        const Rect row{box_.x, box_.y + (i - first_row_) * row_height_, box_.w, row_height_};
        if (i == selected_) draw_well(renderer, row, kMenuGold, 2);
        draw_row(i, row);
    }
    if (can_scroll(-1)) blit_frame(renderer, sprites, "ui.a_ui.main.stup", up_held, up_);
    if (can_scroll(1)) blit_frame(renderer, sprites, "ui.a_ui.main.stdn", down_held, down_);
}

}  // namespace opente::ui
