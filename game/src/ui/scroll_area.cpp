#include "ui/scroll_area.h"

#include <algorithm>
#include <cstdlib>

namespace opente::ui {

namespace {
constexpr int kArrowH = 26;
constexpr int kSliceH = 4;
constexpr int kThumbMinH = 8;
constexpr float kFirstRepeat = 0.3f;
constexpr float kNextRepeat = 0.06f;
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

bool ScrollArea::handle_event(const SDL_Event& e, audio::AudioSystem& audio) {
    if (e.type == SDL_MOUSEWHEEL) {
        if (!box_.contains(e.wheel.mouseX, e.wheel.mouseY)) return false;
        scroll(-e.wheel.y * step_ * 2);
        return true;
    }
    if (e.type == SDL_MOUSEMOTION) {
        mouse_y_ = e.motion.y;
        if (!dragging_) return false;
        const Parts p = parts();
        const int span = p.track.h - p.thumb.h;
        if (span > 0) {
            offset_ = (e.motion.y - grab_ - p.track.y) * (content_ - box_.h) / span;
            scroll(0);
        }
        return true;
    }
    if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT) {
        const int x = e.button.x, y = e.button.y;
        mouse_y_ = y;
        const Parts p = parts();
        if (!scrollable() || x < p.up.x || !box_.contains(x, y)) return false;
        audio.button_down();
        if (p.thumb.contains(x, y)) {
            dragging_ = true;
            grab_ = y - p.thumb.y;
            return true;
        }
        if (p.up.contains(x, y)) held_ = -2;
        else if (p.down.contains(x, y)) held_ = 2;
        else held_ = y < p.thumb.y ? -1 : 1;
        scroll(std::abs(held_) == 2 ? held_ / 2 * step_ : held_ * box_.h);
        wait_ = kFirstRepeat;
        return true;
    }
    if (e.type == SDL_MOUSEBUTTONUP && e.button.button == SDL_BUTTON_LEFT) {
        if (!dragging_ && held_ == 0) return false;
        if (dragging_ || std::abs(held_) == 2) audio.button_up();
        dragging_ = false;
        held_ = 0;
        return true;
    }
    return false;
}

void ScrollArea::update(float dt) {
    if (held_ == 0) return;
    wait_ -= dt;
    if (wait_ > 0.0f) return;
    wait_ = kNextRepeat;
    if (std::abs(held_) == 2) {
        scroll(held_ / 2 * step_);
        return;
    }
    // A held track pages until the thumb reaches the pointer.
    const Parts p = parts();
    if (held_ < 0 ? mouse_y_ < p.thumb.y : mouse_y_ >= p.thumb.y + p.thumb.h)
        scroll(held_ * box_.h);
}

void ScrollArea::render_bar(SDL_Renderer* renderer, SDL_Texture* sheet) const {
    if (!scrollable() || !sheet) return;
    const Parts p = parts();
    const auto blit = [&](int src_y, int src_h, const Rect& dst) {
        const SDL_Rect src{0, src_y, kBarW, src_h};
        const SDL_Rect d = dst.to_sdl();
        SDL_RenderCopy(renderer, sheet, &src, &d);
    };
    const auto tile = [&](int src_y, int x, int top, int bottom) {
        for (int y = top; y < bottom; y += kSliceH)
            blit(src_y, kSliceH, {x, y, kBarW, std::min(kSliceH, bottom - y)});
    };
    constexpr int kBand = 2 * kArrowH;  // where the thumb and track slices start
    tile(kBand + 12, p.track.x, p.track.y, p.track.y + p.track.h);
    blit(kBand, kSliceH, {p.thumb.x, p.thumb.y, kBarW, kSliceH});
    tile(kBand + 4, p.thumb.x, p.thumb.y + kSliceH, p.thumb.y + p.thumb.h - kSliceH);
    blit(kBand + 8, kSliceH, {p.thumb.x, p.thumb.y + p.thumb.h - kSliceH, kBarW, kSliceH});
    blit(held_ == -2 ? kArrowH : 0, kArrowH, p.up);
    blit(held_ == 2 ? 3 * kArrowH + 16 : kBand + 16, kArrowH, p.down);
}

}  // namespace opente::ui
