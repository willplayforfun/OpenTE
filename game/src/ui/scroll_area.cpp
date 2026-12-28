#include "ui/scroll_area.h"

#include <algorithm>
#include <utility>

namespace opente::ui {

namespace {
constexpr int kThumbMinH = 8;

// The scrollbar sheet, from top to bottom: the up arrow, normal then pressed;
// the thumb's top, middle and bottom slices; a slice of the track; the down
// arrow, normal then pressed.
constexpr const char* kSheet = "ui.a_ui.stdc.vscr";
constexpr int kArrowH = 26;
constexpr int kSliceH = 4;
constexpr int kThumbTopY = 2 * kArrowH;
constexpr int kThumbMiddleY = kThumbTopY + kSliceH;
constexpr int kThumbBottomY = kThumbMiddleY + kSliceH;
constexpr int kTrackY = kThumbBottomY + kSliceH;
constexpr int kDownY = kTrackY + kSliceH;
}  // namespace

void ScrollArea::set(const Rect& box, int content_height, int step) {
    box_ = box;
    content_ = content_height;
    step_ = step;
    scroll(0);
}

void ScrollArea::scroll(int by) {
    offset_ = std::clamp(offset_ + by, 0, std::max(0, content_ - box_.h));
}

void ScrollArea::reveal(int top, int bottom) {
    const int turn = 2 * step_;
    const int end = std::max(0, content_ - box_.h);
    while (offset_ < std::min(bottom - box_.h, end)) scroll(turn);
    while (offset_ > std::max(top, 0)) scroll(-turn);
}

ScrollArea::Parts ScrollArea::parts() const {
    const int x = box_.x + box_.w - kBarW;
    Parts p;
    p.up = {x, box_.y, kBarW, kArrowH};
    p.down = {x, box_.y + box_.h - kArrowH, kBarW, kArrowH};
    p.track = {x, box_.y + kArrowH, kBarW, std::max(0, box_.h - 2 * kArrowH)};
    const int range = std::max(1, content_ - box_.h);
    const int thumb_h = std::min(
        p.track.h, std::max(kThumbMinH, p.track.h * box_.h / std::max(1, content_)));
    p.thumb = {x, p.track.y + (p.track.h - thumb_h) * offset_ / range, kBarW, thumb_h};
    return p;
}

ScrollArea::Part ScrollArea::part_at(int x, int y) const {
    if (!scrollable()) return Part::None;
    const Parts p = parts();
    if (p.thumb.contains(x, y)) return Part::Thumb;
    if (p.up.contains(x, y)) return Part::Up;
    if (p.down.contains(x, y)) return Part::Down;
    if (p.track.contains(x, y)) return y < p.thumb.y ? Part::PageUp : Part::PageDown;
    return Part::None;
}

void ScrollArea::step(Part part) {
    switch (part) {
        case Part::Up: scroll(-step_); break;
        case Part::Down: scroll(step_); break;
        case Part::PageUp: scroll(-box_.h); break;
        case Part::PageDown: scroll(box_.h); break;
        case Part::Thumb:
        case Part::None: break;
    }
}

bool ScrollArea::handle_event(const SDL_Event& e, audio::AudioSystem& audio) {
    if (e.type == SDL_MOUSEWHEEL) {
        if (!box_.contains(e.wheel.mouseX, e.wheel.mouseY)) return false;
        scroll(-e.wheel.y * step_ * 2);
        return true;
    }
    if (e.type == SDL_MOUSEMOTION) {
        pointer_ = {e.motion.x, e.motion.y};
        if (held_ != Part::Thumb) return false;
        const Parts p = parts();
        const int span = p.track.h - p.thumb.h;
        if (span > 0) {
            offset_ = (e.motion.y - grab_ - p.track.y) * (content_ - box_.h) / span;
            scroll(0);
        }
        return true;
    }
    if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT) {
        pointer_ = {e.button.x, e.button.y};
        held_ = part_at(e.button.x, e.button.y);
        if (held_ == Part::None) return false;
        audio.button_down();
        grab_ = e.button.y - parts().thumb.y;
        step(held_);
        repeat_.start();
        return true;
    }
    if (e.type == SDL_MOUSEBUTTONUP && e.button.button == SDL_BUTTON_LEFT) {
        const Part released = std::exchange(held_, Part::None);
        if (released == Part::None) return false;
        // The thumb sounds wherever it is let go, an arrow only under the
        // pointer and the track never.
        const bool arrow = released == Part::Up || released == Part::Down;
        if (released == Part::Thumb || (arrow && part_at(e.button.x, e.button.y) == released))
            audio.button_up();
        return true;
    }
    return false;
}

void ScrollArea::update(float dt, audio::AudioSystem& audio) {
    if (held_ == Part::None || held_ == Part::Thumb) return;
    // Only while the pointer stays on it. The thumb coming under the pointer
    // ends the paging.
    if (part_at(pointer_.x, pointer_.y) != held_ || !repeat_.due(dt)) return;
    step(held_);
    audio.button_down();
}

void ScrollArea::render_bar(SDL_Renderer* renderer, render::SpriteCache& sprites) const {
    const render::Texture* sheet = sprites.get(kSheet);
    if (!scrollable() || !sheet) return;
    const Parts p = parts();
    const auto slice = [&](int src_y, int src_h, const Rect& dst) {
        const SDL_Rect src{0, src_y, kBarW, src_h};
        const SDL_Rect d = dst.to_sdl();
        SDL_RenderCopy(renderer, sheet->handle(), &src, &d);
    };
    const auto tile = [&](int src_y, int x, int top, int bottom) {
        for (int y = top; y < bottom; y += kSliceH)
            slice(src_y, kSliceH, {x, y, kBarW, std::min(kSliceH, bottom - y)});
    };
    tile(kTrackY, p.track.x, p.track.y, p.track.y + p.track.h);
    slice(kThumbTopY, kSliceH, {p.thumb.x, p.thumb.y, kBarW, kSliceH});
    tile(kThumbMiddleY, p.thumb.x, p.thumb.y + kSliceH, p.thumb.y + p.thumb.h - kSliceH);
    slice(kThumbBottomY, kSliceH, {p.thumb.x, p.thumb.y + p.thumb.h - kSliceH, kBarW, kSliceH});
    slice(held_ == Part::Up ? kArrowH : 0, kArrowH, p.up);
    slice(held_ == Part::Down ? kDownY + kArrowH : kDownY, kArrowH, p.down);
}

}  // namespace opente::ui
