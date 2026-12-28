#include "ui/route_panel.h"

#include <algorithm>
#include <utility>

#include "render/font.h"
#include "render/font_cache.h"
#include "ui/scaling.h"
#include "ui/text_layout.h"

namespace opente::ui {

namespace {

constexpr int kTopBarH = 20;
constexpr int kW = 306;
constexpr int kH = 695;
constexpr Band kStretch = {300, 420};

constexpr SDL_Color kWhite = {255, 255, 255, 255};
constexpr SDL_Color kGold = {252, 193, 66, 255};
constexpr SDL_Color kRed = {255, 0, 0, 255};
constexpr SDL_Color kBlue = {167, 218, 250, 255};
constexpr SDL_Color kCream = {222, 191, 117, 255};

// In panel coordinates. What lies below the stops moves down on a taller canvas.
constexpr Rect kTitle = {16, 13, 241, 25};
constexpr Rect kName = {23, 66, 202, 20};
constexpr Rect kList = {229, 67, 22, 18};
constexpr Rect kRouteList = {19, 85, 206, 103};
constexpr Rect kNew = {10, 93, 24, 24};
constexpr Rect kNewLabel = {35, 95, 55, 17};
constexpr Rect kSave = {98, 93, 24, 24};
constexpr Rect kSaveLabel = {128, 95, 45, 17};
constexpr Rect kDelete = {178, 93, 24, 24};
constexpr Rect kDeleteLabel = {205, 95, 70, 17};
constexpr Rect kStops = {1, 132, 295, 309};
constexpr Rect kBrick = {1, 454, 271, 31};
constexpr Rect kAdd = {20, 460, 24, 24};
constexpr Rect kAddLabel = {45, 462, 121, 17};
constexpr Rect kFold = {179, 460, 22, 22};
constexpr Rect kFoldLabel = {203, 462, 55, 17};
constexpr Rect kMarket = {30, 513, 185, 20};
constexpr Rect kCenter = {235, 512, 26, 27};
constexpr Rect kGoods = {12, 542, 281, 126};

// A stop, in its own coordinates. Folded, it keeps only its number, its market
// and its goods.
constexpr int kStopW = 265;
constexpr int kUnfoldedCargoY = 78, kFoldedCargoY = 28;
constexpr int kOneRowH = 25, kTwoRowsH = 52, kDividerH = 10;
constexpr Rect kNumber = {16, 0, 233, 18};
constexpr Rect kShortNumber = {9, 0, 62, 17};
constexpr Rect kTransporter = {9, 17, 62, 53};
constexpr Rect kMarketButton = {75, 17, 185, 20};
constexpr int kGuardX = 86, kGuardY = 38, kGuardW = 29, kGuardH = 32;
constexpr int kGuardSlotX[] = {8, 48, 89, 130};
constexpr int kSlotX = 1, kSlotStep = 26, kSlotSize = 23;
constexpr int kSlotsPerRow = 10;

constexpr int kGoodW = 245, kGoodH = 25;
constexpr int kMeterW = 191, kFillW = 189;

constexpr int kMenuX = 12, kMenuW = 251, kMenuH = 105;
constexpr int kMenuRowH = 17, kMenuPad = 5, kMenuLightW = 193;
constexpr int kRouteRowH = 19;

Rect shifted(const Rect& r, int dx, int dy) { return {r.x + dx, r.y + dy, r.w, r.h}; }

Rect guard_rect(const Rect& stop, int i) {
    return {stop.x + kGuardX + kGuardSlotX[i], stop.y + kGuardY, kGuardW, kGuardH};
}

/// A square of a stop's goods, `top` below the stop's own top.
Rect slot_rect(const Rect& stop, int top, int i) {
    return {stop.x + kSlotX + i % kSlotsPerRow * kSlotStep,
            stop.y + top + i / kSlotsPerRow * kSlotStep, kSlotSize, kSlotSize};
}

/// The first `w` pixels of a picture (all of it if `w` is 0), at its own size.
void blit(SDL_Renderer* renderer, render::SpriteCache& sprites, const std::string& id, int x,
          int y, int w = 0) {
    const render::Texture* texture = sprites.get(id);
    if (!texture) return;
    const SDL_Rect src{0, 0, w > 0 ? std::min(w, texture->width()) : texture->width(),
                       texture->height()};
    const SDL_Rect dst{x, y, src.w, src.h};
    SDL_RenderCopy(renderer, texture->handle(), &src, &dst);
}

/// One frame of a sheet whose frames stand side by side, each the size of `box`.
void blit_frame(SDL_Renderer* renderer, render::SpriteCache& sprites, const std::string& id,
                int frame, const Rect& box) {
    if (const render::Texture* texture = sprites.get(id)) {
        const SDL_Rect src{frame * box.w, 0, box.w, box.h};
        const SDL_Rect dst = box.to_sdl();
        SDL_RenderCopy(renderer, texture->handle(), &src, &dst);
    }
}

void clip_to(SDL_Renderer* renderer, const Rect& box) {
    const SDL_Rect clip = box.to_sdl();
    SDL_RenderSetClipRect(renderer, &clip);
}

}  // namespace

RoutePanel::RoutePanel(const data::DataRegistry& registry, render::SpriteCache& sprites,
                       audio::AudioSystem& audio)
    : registry_(&registry), sprites_(&sprites), audio_(&audio) {}

void RoutePanel::set_view(RouteView view) {
    if (view.market != view_.market) picked_good_.clear();
    view_ = std::move(view);
    set_scrolls();
}

void RoutePanel::open_menu(std::vector<MenuItem> items, int stop, bool below_transporter,
                           int current, std::function<void(int, bool)> choose) {
    menu_ = std::move(items);
    marked_ = current;
    menu_stop_ = stop;
    menu_low_ = below_transporter;
    choose_ = std::move(choose);
    listing_ = false;
    typing_ = false;
    menu_scroll_.reset();
    set_scrolls();
}

void RoutePanel::show_stop(int stop) {
    set_scrolls();
    if (stop < 0 || stop >= static_cast<int>(view_.stops.size())) return;
    const auto at = static_cast<std::size_t>(stop);
    const int top = stop_top(at);
    const int past = top + stop_height(view_.stops[at]) - stops_rect().h;
    // Move just far enough, one step of the list at a time.
    SDL_Event wheel{};
    wheel.type = SDL_MOUSEWHEEL;
    wheel.wheel.mouseX = stops_rect().x + 1;
    wheel.wheel.mouseY = stops_rect().y + 1;
    for (int i = 0; i < 1000; ++i) {
        const int offset = stop_scroll_.offset();
        wheel.wheel.y = offset < past ? -1 : offset > top ? 1 : 0;
        if (wheel.wheel.y == 0) break;
        stop_scroll_.handle_event(wheel, *audio_);
        if (stop_scroll_.offset() == offset) break;
    }
}

void RoutePanel::layout(Rect window_bounds) {
    extra_h_ = std::max(0, window_bounds.h - kBaseH);
    bounds_ = {0, kTopBarH, kW, kH + extra_h_};
    set_scrolls();
}

Rect RoutePanel::at(const Rect& r) const {
    // Everything under the list of stops rides the bottom of a taller panel.
    const int lower = r.y >= kBrick.y ? extra_h_ : 0;
    return shifted(r, bounds_.x, bounds_.y + lower);
}

Rect RoutePanel::stops_rect() const {
    Rect r = at(kStops);
    r.h += extra_h_;
    return r;
}

Rect RoutePanel::goods_rect() const { return at(kGoods); }

int RoutePanel::cargo_top() const { return view_.folded ? kFoldedCargoY : kUnfoldedCargoY; }

int RoutePanel::cargo_height(const RouteStopRow& row) const {
    const bool two = row.capacity > kSlotsPerRow ||
                     static_cast<int>(row.cargo.size()) > kSlotsPerRow;
    return two ? kTwoRowsH : kOneRowH;
}

int RoutePanel::stop_height(const RouteStopRow& row) const {
    return cargo_top() + cargo_height(row) + kDividerH;
}

int RoutePanel::stop_top(std::size_t stop) const {
    int top = 0;
    for (std::size_t i = 0; i < stop && i < view_.stops.size(); ++i)
        top += stop_height(view_.stops[i]);
    return top;
}

Rect RoutePanel::stop_rect(std::size_t stop) const {
    const Rect list = stops_rect();
    const int height = stop < view_.stops.size() ? stop_height(view_.stops[stop]) : 0;
    return {list.x, list.y + stop_top(stop) - stop_scroll_.offset(), kStopW, height};
}

Rect RoutePanel::market_button(const Rect& stop) const {
    Rect r = shifted(kMarketButton, stop.x, stop.y);
    if (view_.folded) r.y = stop.y;
    return r;
}

Rect RoutePanel::menu_rect() const {
    const Rect stop = stop_rect(static_cast<std::size_t>(menu_stop_));
    const Rect market = market_button(stop);
    const int y = menu_low_ ? stop.y + kTransporter.y + kTransporter.h
                            : market.y + market.h + 2;
    const int lowest = bounds_.y + bounds_.h - kMenuH;
    return {bounds_.x + kMenuX, std::min(y, lowest), kMenuW, kMenuH};
}

Rect RoutePanel::route_list_rect() const { return at(kRouteList); }

void RoutePanel::set_scrolls() {
    stop_scroll_.set(stops_rect(), stop_top(view_.stops.size()), 26);
    good_scroll_.set(goods_rect(), static_cast<int>(view_.goods.size()) * kGoodH, kGoodH);
    Rect menu = menu_rect();
    menu = {menu.x + kMenuPad, menu.y + kMenuPad, menu.w - 2 * kMenuPad,
            menu.h - 2 * kMenuPad};
    menu_scroll_.set(menu, static_cast<int>(menu_.size()) * kMenuRowH, kMenuRowH);
    Rect routes = route_list_rect();
    routes = {routes.x + 4, routes.y + 4, routes.w - 8, routes.h - 8};
    route_scroll_.set(routes, static_cast<int>(view_.routes.size()) * kRouteRowH, kRouteRowH);
}

void RoutePanel::update(float dt) {
    if (!menu_.empty()) {
        menu_scroll_.update(dt);
    } else if (listing_) {
        route_scroll_.update(dt);
    } else {
        stop_scroll_.update(dt);
        good_scroll_.update(dt);
    }
}

RoutePanel::Button RoutePanel::button_at(int x, int y) const {
    const auto on = [&](const Rect& r) { return at(r).contains(x, y); };
    if (on(kList)) return Button::List;
    if (on(kNew)) return Button::New;
    if (on(kSave)) return Button::Save;
    if (on(kDelete)) return Button::Delete;
    if (on(kAdd)) return Button::Add;
    if (on(kFold)) return Button::Fold;
    if (on(kCenter)) return Button::Center;
    if (!view_.market.empty() && on(kMarket)) return Button::Market;
    return Button::None;
}

bool RoutePanel::over_market_name(int x, int y) const {
    return menu_.empty() && !listing_ && !view_.market.empty() && at(kMarket).contains(x, y);
}

bool RoutePanel::menu_event(const SDL_Event& e) {
    if (menu_scroll_.handle_event(e, *audio_)) return true;
    const Rect list = menu_scroll_.box();
    if (e.type == SDL_MOUSEMOTION && list.contains(e.motion.x, e.motion.y)) {
        const int item = (e.motion.y - list.y + menu_scroll_.offset()) / kMenuRowH;
        if (item < static_cast<int>(menu_.size()) &&
            menu_[static_cast<std::size_t>(item)].usable)
            marked_ = item;
    }
    if (e.type != SDL_MOUSEBUTTONDOWN) return e.type == SDL_MOUSEWHEEL;
    if (e.button.button == SDL_BUTTON_LEFT && list.contains(e.button.x, e.button.y)) {
        const int item = (e.button.y - list.y + menu_scroll_.offset()) / kMenuRowH;
        if (item < static_cast<int>(menu_.size()) &&
            menu_[static_cast<std::size_t>(item)].usable) {
            audio_->play(audio::Cue::ListRow);
            const auto choose = choose_;
            menu_.clear();
            if (choose) choose(item, (SDL_GetModState() & KMOD_SHIFT) != 0);
        }
        return true;
    }
    if (!menu_rect().contains(e.button.x, e.button.y)) menu_.clear();
    return true;
}

void RoutePanel::click_stop(int x, int y, bool shift) {
    for (std::size_t i = 0; i < view_.stops.size(); ++i) {
        const Rect stop = stop_rect(i);
        if (!stop.contains(x, y)) continue;
        const int index = static_cast<int>(i);
        if (on_select_stop) on_select_stop(index);
        const bool whole = !view_.folded;
        if (market_button(stop).contains(x, y)) {
            audio_->button_down();
            if (on_market_button) on_market_button(index);
        } else if (whole && shifted(kTransporter, stop.x, stop.y).contains(x, y)) {
            audio_->button_down();
            if (on_transporter_button) on_transporter_button(index);
        } else {
            for (int g = 0; g < 4; ++g)
                if (whole && guard_rect(stop, g).contains(x, y) && on_guard_slot)
                    on_guard_slot(index, g, shift);
            const RouteStopRow& row = view_.stops[i];
            for (std::size_t c = 0; c < row.cargo.size(); ++c) {
                if (!slot_rect(stop, cargo_top(), static_cast<int>(c)).contains(x, y))
                    continue;
                const std::string good = row.cargo[c].id;  // the view is about to change
                if (on_cargo) on_cargo(index, good);
                break;
            }
        }
        return;
    }
}

bool RoutePanel::handle_event(const SDL_Event& e) {
    if (typing_ && (e.type == SDL_TEXTINPUT || e.type == SDL_KEYDOWN || e.type == SDL_KEYUP)) {
        std::string name = view_.name;
        if (e.type == SDL_TEXTINPUT) {
            // The game's fonts and names are ASCII.
            const unsigned char c = static_cast<unsigned char>(e.text.text[0]);
            if (c < 32 || c > 126 || name.size() >= 30) {
                audio_->play(audio::Cue::KeyRefused);
                return true;
            }
            name += e.text.text[0];
            audio_->play(audio::Cue::KeyTyped);
        } else if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_BACKSPACE) {
            if (name.empty()) return true;
            name.pop_back();
            audio_->play(audio::Cue::KeyErased);
        } else {
            if (e.type == SDL_KEYDOWN &&
                (e.key.keysym.sym == SDLK_RETURN || e.key.keysym.sym == SDLK_ESCAPE))
                typing_ = false;
            return true;
        }
        if (on_rename) on_rename(name);
        return true;
    }

    const bool pointer = e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_MOUSEBUTTONUP;
    if (!menu_.empty()) {
        if (menu_event(e)) return true;
        return pointer;
    }
    if (listing_) {
        if (route_scroll_.handle_event(e, *audio_)) return true;
        if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT) {
            const Rect list = route_scroll_.box();
            listing_ = false;
            if (list.contains(e.button.x, e.button.y)) {
                const int row = (e.button.y - list.y + route_scroll_.offset()) / kRouteRowH;
                if (row < static_cast<int>(view_.routes.size())) {
                    audio_->play(audio::Cue::ListRow);
                    if (on_pick_route) on_pick_route(row);
                }
            }
            return true;
        }
    } else if (stop_scroll_.handle_event(e, *audio_) || good_scroll_.handle_event(e, *audio_)) {
        return true;
    }
    if (e.type == SDL_MOUSEWHEEL) return bounds_.contains(e.wheel.mouseX, e.wheel.mouseY);
    if (e.type == SDL_MOUSEMOTION) return bounds_.contains(e.motion.x, e.motion.y);

    if (e.type == SDL_MOUSEBUTTONDOWN) {
        const int x = e.button.x, y = e.button.y;
        const bool left = e.button.button == SDL_BUTTON_LEFT;
        if (!bounds_.contains(x, y)) {
            typing_ = false;
            return false;
        }
        typing_ = left && at(kName).contains(x, y);
        if (typing_) {
            SDL_StartTextInput();
            return true;
        }
        if (goods_rect().contains(x, y)) {
            const Rect list = goods_rect();
            const int row = (y - list.y + good_scroll_.offset()) / kGoodH;
            if (row < static_cast<int>(view_.goods.size()) && x < list.x + kGoodW &&
                (left || e.button.button == SDL_BUTTON_RIGHT)) {
                const std::string good = view_.goods[static_cast<std::size_t>(row)].id;
                picked_good_ = good;
                if (on_good) on_good(good, left);
            }
            return true;
        }
        if (!left) return true;
        pressed_ = button_at(x, y);
        if (pressed_ != Button::None) {
            audio_->button_down();
        } else if (stops_rect().contains(x, y)) {
            click_stop(x, y, (SDL_GetModState() & KMOD_SHIFT) != 0);
        }
        return true;
    }

    if (e.type == SDL_MOUSEBUTTONUP && e.button.button == SDL_BUTTON_LEFT) {
        const Button pressed = std::exchange(pressed_, Button::None);
        if (pressed == Button::None) return false;
        if (button_at(e.button.x, e.button.y) != pressed) return true;
        audio_->button_up();
        switch (pressed) {
            case Button::List: listing_ = !view_.routes.empty(); break;
            case Button::New: if (on_new) on_new(); break;
            case Button::Save: if (on_save) on_save(); break;
            case Button::Delete: if (on_delete) on_delete(); break;
            case Button::Add: if (on_add_stop) on_add_stop(); break;
            case Button::Fold: if (on_fold) on_fold(); break;
            case Button::Center:
            case Button::Market: if (on_center) on_center(); break;
            case Button::None: break;
        }
        return true;
    }
    return false;
}

std::string RoutePanel::hint(int x, int y) const {
    if (!bounds_.contains(x, y)) return {};
    if (!menu_.empty()) {
        const Rect list = menu_scroll_.box();
        if (list.contains(x, y)) {
            const int item = (y - list.y + menu_scroll_.offset()) / kMenuRowH;
            if (item < static_cast<int>(menu_.size()))
                return menu_[static_cast<std::size_t>(item)].hint;
        }
        if (menu_rect().contains(x, y)) return {};
    }
    switch (button_at(x, y)) {
        case Button::List: return "Edit existing routes";
        case Button::New: return "Clear this route";
        case Button::Save: return "Save this route as named above";
        case Button::Delete: return "Delete this route";
        case Button::Add: return "Add another stop to this route";
        case Button::Fold: return registry_->text("merc.hint.fold", "");
        case Button::Center: return "Center on Market";
        case Button::Market: break;  // the controller describes the market
        case Button::None: break;
    }
    if (goods_rect().contains(x, y)) {
        const int row = (y - goods_rect().y + good_scroll_.offset()) / kGoodH;
        return row < static_cast<int>(view_.goods.size())
                   ? view_.goods[static_cast<std::size_t>(row)].name
                   : std::string();
    }
    if (!stops_rect().contains(x, y)) return {};
    for (std::size_t i = 0; i < view_.stops.size(); ++i) {
        const Rect stop = stop_rect(i);
        if (!stop.contains(x, y)) continue;
        const RouteStopRow& row = view_.stops[i];
        if (market_button(stop).contains(x, y)) return "Select Market or Remove Stop";
        if (shifted(view_.folded ? kShortNumber : kNumber, stop.x, stop.y).contains(x, y))
            return "Market number display";
        if (!view_.folded && shifted(kTransporter, stop.x, stop.y).contains(x, y))
            return "Select Transporter to depart on";
        for (int g = 0; g < 4; ++g) {
            if (view_.folded || !guard_rect(stop, g).contains(x, y)) continue;
            return g < static_cast<int>(row.guards.size())
                       ? row.guards[static_cast<std::size_t>(g)].name + "\n" +
                             registry_->text("rout.hint.grem", "")
                       : registry_->text("rout.hint.empg", "Empty guard slot");
        }
        for (std::size_t c = 0; c < row.cargo.size(); ++c)
            if (slot_rect(stop, cargo_top(), static_cast<int>(c)).contains(x, y))
                return row.cargo[c].name;
    }
    return {};
}

void RoutePanel::render(SDL_Renderer* renderer, FontCache& fonts) const {
    if (const render::Texture* back = sprites_->get("ui.a_ui.rout.back"))
        draw_heightened(renderer, back->handle(), kW, kH, bounds_.x, bounds_.y, bounds_.h,
                        kStretch);
    render::BitmapFont* title = fonts.get("seri", 11);
    render::BitmapFont* small = fonts.get("seri", 9);
    render::BitmapFont* text = fonts.get("sans", 10);
    draw_line(renderer, title, "R   O   U   T   E  S", at(kTitle), kGold, true, 1);
    draw_line(renderer, text, typing_ ? view_.name + "|" : view_.name, at(kName), kWhite,
              false, 1);
    blit_frame(renderer, *sprites_, "ui.a_ui.stdc.down", pressed_ == Button::List, at(kList));

    const auto button = [&](Button which, const Rect& box, const Rect& label,
                            const std::string& words) {
        blit_frame(renderer, *sprites_, "ui.a_ui.play.orde", pressed_ == which, at(box));
        draw_line(renderer, small, words, at(label), kCream, false, 1);
    };
    button(Button::New, kNew, kNewLabel, "New");
    button(Button::Save, kSave, kSaveLabel, "SAVE");
    button(Button::Delete, kDelete, kDeleteLabel, "DELETE");

    clip_to(renderer, stops_rect());
    for (std::size_t i = 0; i < view_.stops.size(); ++i) render_stop(renderer, fonts, i);
    SDL_RenderSetClipRect(renderer, nullptr);
    const render::Texture* bar = sprites_->get("ui.a_ui.stdc.vscr");
    SDL_Texture* sheet = bar ? bar->handle() : nullptr;
    stop_scroll_.render_bar(renderer, sheet);

    const Rect brick = at(kBrick);
    blit(renderer, *sprites_, "ui.a_ui.rout.brik", brick.x, brick.y);
    blit_frame(renderer, *sprites_, "ui.a_ui.stdc.mbut", pressed_ == Button::Add, at(kAdd));
    std::string add = registry_->text("rout.labl.addm", "Add Market #[1]");
    replace_token(add, "[1]", std::to_string(view_.stops.size() + 1));
    draw_line(renderer, small, add, at(kAddLabel), kCream, false, 1);
    // The fold art is folded, folded and held, unfolded, unfolded and held.
    blit_frame(renderer, *sprites_, "ui.a_ui.play.fold",
               (view_.folded ? 0 : 2) + (pressed_ == Button::Fold), at(kFold));
    draw_line(renderer, small,
              view_.folded ? registry_->text("rout.labl.unfo", "Unfold")
                           : registry_->text("rout.labl.fold", "Fold"),
              at(kFoldLabel), kCream, false, 1);

    if (!view_.market.empty()) {
        blit_frame(renderer, *sprites_, "ui.a_ui.rout.butt", 0, at(kMarket));
        const Rect name{at(kMarket).x + 4, at(kMarket).y, at(kMarket).w - 8, at(kMarket).h};
        draw_clipped_line(renderer, fit_width(fonts, "seri", 9, view_.market, name.w),
                          view_.market, name, kCream, true, 1);
        blit_frame(renderer, *sprites_, "ui.a_ui.stdc.cent", pressed_ == Button::Center,
                   at(kCenter));
    }

    const Rect goods = goods_rect();
    clip_to(renderer, goods);
    for (std::size_t i = 0; i < view_.goods.size(); ++i) {
        const Rect row{goods.x, goods.y + static_cast<int>(i) * kGoodH - good_scroll_.offset(),
                       kGoodW, kGoodH};
        if (row.y >= goods.y + goods.h || row.y + row.h <= goods.y) continue;
        if (view_.goods[i].id == picked_good_)
            blit(renderer, *sprites_, "ui.a_ui.rout.sele", row.x, row.y, row.w);
        render_good(renderer, fonts, view_.goods[i], row);
    }
    SDL_RenderSetClipRect(renderer, nullptr);
    good_scroll_.render_bar(renderer, sheet);

    if (listing_) {
        const Rect box = route_list_rect();
        blit(renderer, *sprites_, "ui.a_ui.rout.rlba", box.x, box.y);
        const Rect list = route_scroll_.box();
        clip_to(renderer, list);
        for (std::size_t i = 0; i < view_.routes.size(); ++i)
            draw_line(renderer, text, view_.routes[i],
                      {list.x + 2,
                       list.y + static_cast<int>(i) * kRouteRowH - route_scroll_.offset(),
                       list.w - 2, kRouteRowH},
                      kWhite, false, 1);
        SDL_RenderSetClipRect(renderer, nullptr);
        route_scroll_.render_bar(renderer, sheet);
    }

    if (!menu_.empty()) {
        const Rect box = menu_rect();
        blit(renderer, *sprites_, "ui.a_ui.rout.meba", box.x, box.y);
        const Rect list = menu_scroll_.box();
        clip_to(renderer, list);
        for (std::size_t i = 0; i < menu_.size(); ++i) {
            const int y = list.y + static_cast<int>(i) * kMenuRowH - menu_scroll_.offset();
            if (static_cast<int>(i) == marked_) {
                // The light is taller than a row, so only its top is used.
                SDL_Rect light{0, 0, kMenuLightW, kMenuRowH};
                const SDL_Rect dst{list.x, y, kMenuLightW, kMenuRowH};
                if (const render::Texture* sele = sprites_->get("ui.a_ui.rout.sele"))
                    SDL_RenderCopy(renderer, sele->handle(), &light, &dst);
            }
            draw_line(renderer, text, menu_[i].text, {list.x + 2, y, list.w - 2, kMenuRowH},
                      menu_[i].usable ? kWhite : kRed, false, 1);
        }
        SDL_RenderSetClipRect(renderer, nullptr);
        menu_scroll_.render_bar(renderer, sheet);
    }
}

void RoutePanel::render_stop(SDL_Renderer* renderer, FontCache& fonts, std::size_t index) const {
    const RouteStopRow& row = view_.stops[index];
    const Rect stop = stop_rect(index);
    const Rect list = stops_rect();
    if (stop.y >= list.y + list.h || stop.y + stop.h <= list.y) return;
    if (static_cast<int>(index) == view_.selected) {
        // The picked stop is lit; the light is taller than any stop.
        if (const render::Texture* light = sprites_->get("ui.a_ui.play.sel4")) {
            const SDL_Rect src{0, 0, light->width(), std::min(stop.h, light->height())};
            const SDL_Rect dst{stop.x, stop.y, src.w, src.h};
            SDL_RenderCopy(renderer, light->handle(), &src, &dst);
        }
    }

    if (view_.folded) {
        std::string number = registry_->text("rout.labl.mnum", "#[1]");
        replace_token(number, "[1]", std::to_string(index + 1));
        draw_line(renderer, fonts.get("sans", 9), number,
                  shifted(kShortNumber, stop.x, stop.y), kWhite, true, 1);
    } else {
        std::string number = registry_->text("rout.labl.depa", "Depart Market #[1] with:");
        replace_token(number, "[1]", std::to_string(index + 1));
        draw_line(renderer, fonts.get("sans", 9), number, shifted(kNumber, stop.x, stop.y),
                  kWhite, true, 1);

        blit_frame(renderer, *sprites_, "ui.a_ui.rout.tran", 0,
                   shifted(kTransporter, stop.x, stop.y));
        if (!row.transporter.empty())
            blit(renderer, *sprites_, row.transporter, stop.x + kTransporter.x,
                 stop.y + kTransporter.y);

        for (int g = 0; g < 4; ++g) {
            const Rect box = guard_rect(stop, g);
            blit_frame(renderer, *sprites_, "ui.a_ui.rout.guar", 0, box);
            blit(renderer, *sprites_,
                 g < static_cast<int>(row.guards.size())
                     ? row.guards[static_cast<std::size_t>(g)].icon
                     : std::string("ui.d_ui.guar.slot"),
                 box.x + 6, box.y + 2);
        }
    }

    const Rect market = market_button(stop);
    blit_frame(renderer, *sprites_, "ui.a_ui.rout.butt", 0, market);
    // A long name is set smaller so that it stays on the button.
    const Rect words{market.x + 4, market.y, market.w - 8, market.h};
    draw_clipped_line(renderer, fit_width(fonts, "sans", 11, row.market, words.w), row.market,
                      words, kGold, true, 1);

    const int slots = std::max(row.capacity, static_cast<int>(row.cargo.size()));
    for (int i = 0; i < slots; ++i) {
        const Rect box = slot_rect(stop, cargo_top(), i);
        blit(renderer, *sprites_, "ui.a_ui.play.slot", box.x, box.y);
        if (i < static_cast<int>(row.cargo.size()))
            blit(renderer, *sprites_, row.cargo[static_cast<std::size_t>(i)].icon, box.x, box.y);
    }
    blit(renderer, *sprites_, "ui.a_ui.play.deco", stop.x + 4, stop.y + stop.h - kDividerH);
}

void RoutePanel::render_good(SDL_Renderer* renderer, FontCache& fonts, const RouteGoodRow& good,
                             const Rect& row) const {
    render::BitmapFont* small = fonts.get("clea", 8);
    const auto art = [&](const std::string& id, int x, int y, int w = 0) {
        blit(renderer, *sprites_, id, row.x + x, row.y + y, w);
    };
    const std::string items = "ui.a_ui.comm.item.";
    draw_line(renderer, small, std::to_string(good.quantity), {row.x, row.y + 3, 26, 16},
              kWhite, true, 1);
    art(good.icon, 28, 1);
    draw_line(renderer, fonts.get("sans", 10), good.name, {row.x + 52, row.y, 141, 16}, kWhite,
              false, 1);
    if (good.demanded) art(items + "darr", 2, 17);
    if (good.produced) art(items + "parr", 14, 17);

    const int units = good.price > 0 ? good.wanted / good.price : 0;
    art(items + "demb", 53, 14);
    if (units > 0) {
        art(items + "demf", 54, 15);
        for (int i = 1; i <= units; ++i)
            art(items + "demi",
                53 + static_cast<int>(static_cast<long long>(kMeterW) * i * good.price /
                                      good.wanted) - 1,
                14);
    } else if (good.wanted > 0 && good.price > 0) {
        const int fill = kFillW * good.wanted / good.price;
        if (fill > 0) art(items + "demf", 54, 15, fill);
    }

    draw_line(renderer, small, std::to_string(good.price), {row.x + 194, row.y, 36, 16},
              good.price > good.base   ? kBlue
              : good.price < good.base ? kGold
                                       : kWhite,
              false, 1);
    art("ui.a_ui.stdc.coin", 232, 3);
}

}  // namespace opente::ui
