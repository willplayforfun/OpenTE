#include "gameplay/map_window.h"

#include <algorithm>
#include <utility>

#include "gameplay/event_text.h"
#include "ui/palette.h"
#include "ui/sprite_draw.h"
#include "ui/text_layout.h"

namespace opente::gameplay {

void draw_text(SDL_Renderer* renderer, const render::BitmapFont* font, const std::string& text,
               const ui::Rect& box, SDL_Color color, Across across, Down down) {
    constexpr SDL_Color kShadow = {63, 56, 48, 255};
    if (!font || text.empty()) return;
    const int width = font->measure_text(text.c_str());
    const int height = ui::cell_height(*font);
    int x = box.x;
    if (across == Across::Centre) x += (box.w - width) / 2;
    else if (across == Across::Right) x += box.w - width;
    int top = box.y;
    if (down == Down::Middle) top += (box.h - height) / 2;
    else if (down == Down::Bottom) top += box.h - height;
    const int baseline = top + font->ascender();
    font->draw_text(renderer, text.c_str(), x, baseline + 1, kShadow);
    font->draw_text(renderer, text.c_str(), x, baseline, color);
}

MapWindow::MapWindow(const Context& context, const Place& place, SDL_Point anchor,
                     SDL_Point opening_size)
    : registry_(&context.registry),
      session_(&context.session),
      sprites_(&context.sprites),
      messages_(&context.messages),
      audio_(&context.audio),
      place_(place),
      position_{anchor.x - opening_size.x / 2, anchor.y - opening_size.y / 2} {}

const world::PlacedBuilding* MapWindow::building() const {
    return session_->world().region(place_.region).building_with_corner(place_.x, place_.y);
}

void MapWindow::layout(ui::Rect canvas) {
    canvas_ = canvas;
    const SDL_Point size = this->size();
    position_.x = std::clamp(position_.x, 0, std::max(0, canvas.w - size.x));
    position_.y = std::clamp(position_.y, 0, std::max(0, canvas.h - size.y));
    bounds_ = {position_.x, position_.y, size.x, size.y};
    place_list();
}

void MapWindow::update(float dt) {
    layout(canvas_);
    list_.update(dt, *audio_);
}

MapWindow::Button MapWindow::any_button_at(int x, int y) const {
    if (ui::shifted(close_box(), bounds_.x, bounds_.y).contains(x, y)) return {kCloseButton, ""};
    return button_at(x, y);
}

bool MapWindow::handle_event(const SDL_Event& e) {
    switch (e.type) {
        case SDL_MOUSEWHEEL:
            if (!bounds_.contains(e.wheel.mouseX, e.wheel.mouseY)) return false;
            list_.handle_event(e, *audio_);
            return true;
        case SDL_MOUSEBUTTONDOWN: {
            const int x = e.button.x, y = e.button.y;
            if (!bounds_.contains(x, y)) return false;
            if (e.button.button != SDL_BUTTON_LEFT) return true;
            if (list_.handle_event(e, *audio_)) {
                scrolling_ = true;
                return true;
            }
            held_ = any_button_at(x, y);
            if (held_.id != kNoButton) {
                audio_->button_down();
            } else if (list_.box().contains(x, y)) {
                click_list(x, y);
            } else {
                // Anywhere else picks the window up.
                dragging_ = true;
                grab_ = {x - bounds_.x, y - bounds_.y};
            }
            return true;
        }
        case SDL_MOUSEMOTION: {
            pointer_ = {e.motion.x, e.motion.y};
            // The list keeps track of the pointer even while it is not held.
            const bool scrolled = list_.handle_event(e, *audio_);
            if (!dragging_) return scrolled;
            position_ = {e.motion.x - grab_.x, e.motion.y - grab_.y};
            layout(canvas_);
            return true;
        }
        case SDL_MOUSEBUTTONUP: {
            const int x = e.button.x, y = e.button.y;
            if (e.button.button != SDL_BUTTON_LEFT) return bounds_.contains(x, y);
            if (std::exchange(scrolling_, false)) {
                list_.handle_event(e, *audio_);
                return true;
            }
            if (std::exchange(dragging_, false)) return true;
            const Button pressed = std::exchange(held_, {});
            if (pressed.id == kNoButton) return bounds_.contains(x, y);
            if (any_button_at(x, y) != pressed) return true;
            audio_->button_up();
            if (pressed.id == kCloseButton) close_requested_ = true;
            else click(pressed);
            return true;
        }
        default:
            return false;
    }
}

void MapWindow::draw_close_button(SDL_Renderer* renderer) const {
    ui::blit_frame(renderer, *sprites_, "ui.a_ui.stdc.quit", held(kCloseButton),
                   ui::shifted(close_box(), bounds_.x, bounds_.y));
}

void MapWindow::draw_title(SDL_Renderer* renderer, ui::FontCache& fonts,
                           const std::string& title) const {
    draw_text(renderer, fonts.get("seri", 11), title, at(32, 13, 193, 20), ui::kGold,
              Across::Centre);
    draw_close_button(renderer);
    draw_event_icons(renderer);
}

std::vector<const sim::ActiveEvent*> MapWindow::shown_events() const {
    const world::PlacedBuilding* shown = building();
    if (!shown) return {};
    const sim::Economy& economy = session_->economy();
    const sim::Market* market = economy.market_at(place_.region, shown->x, shown->y);
    const sim::Member* member = economy.member_at(place_.region, shown->x, shown->y);
    if (!market || !member) return {};
    return session_->events().on_building(*market, *member);
}

void MapWindow::draw_event_icons(SDL_Renderer* renderer) const {
    constexpr int kArt = 18;
    const std::vector<const sim::ActiveEvent*> events = shown_events();
    for (int i = 0; i < kEventSlots && i < static_cast<int>(events.size()); ++i) {
        const ui::Rect box = event_box(i);
        ui::blit(renderer, *sprites_,
                 small_event_icon(events[static_cast<std::size_t>(i)]->type),
                 box.x + (box.w - kArt) / 2, box.y + (box.h - kArt) / 2);
    }
}

std::string MapWindow::event_hint(int x, int y) const {
    if (gone()) return "";
    const std::vector<const sim::ActiveEvent*> events = shown_events();
    for (int i = 0; i < kEventSlots && i < static_cast<int>(events.size()); ++i)
        if (event_box(i).contains(x, y))
            return event_description(*registry_, *events[static_cast<std::size_t>(i)]);
    return "";
}

}  // namespace opente::gameplay
