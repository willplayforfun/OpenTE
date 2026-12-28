#include "ui/merchant_panel.h"

#include <algorithm>
#include <utility>

#include "render/font.h"
#include "render/font_cache.h"
#include "ui/number_format.h"
#include "ui/scaling.h"
#include "ui/text_layout.h"

namespace opente::ui {

namespace {

constexpr int kTopBarH = 20;
constexpr int kW = 306;
constexpr int kH = 696;
// Rows of the background, inside the list, that repeat on a taller canvas.
constexpr Band kStretch = {300, 420};

constexpr SDL_Color kWhite = {255, 255, 255, 255};
constexpr SDL_Color kGold = {252, 193, 66, 255};
constexpr SDL_Color kCream = {222, 191, 117, 255};

// In panel coordinates. The footers move down on a taller canvas.
constexpr Rect kTitle = {16, 15, 241, 25};
constexpr int kListY = 57;
constexpr int kListH = 540;
constexpr int kRowW = 296;

// A candidate, in its row.
constexpr int kRowH = 81;
constexpr Rect kName = {9, 15, 168, 20};
constexpr Rect kIcon = {9, 40, 25, 23};
constexpr Rect kAbility = {40, 45, 233, 17};

// The footer of the hire view.
constexpr Rect kFootDeco = {4, 593, 266, 25};
constexpr Rect kHireButton = {28, 626, 31, 29};
constexpr Rect kHireLabel = {61, 632, 193, 17};
constexpr Rect kShowRosterButton = {28, 662, 24, 23};
constexpr Rect kShowRosterLabel = {56, 664, 200, 17};

// The footer of the roster.
constexpr Rect kFoldAllButton = {17, 626, 22, 22};
constexpr Rect kFoldAllLabel = {40, 628, 52, 17};
constexpr Rect kCenterButton = {94, 626, 26, 27};
constexpr Rect kCenterLabel = {118, 628, 53, 17};
constexpr Rect kOrdersButton = {173, 626, 24, 24};
constexpr Rect kOrdersLabel = {198, 628, 80, 17};
constexpr Rect kNewButton = {28, 662, 24, 23};
constexpr Rect kNewLabel = {54, 662, 225, 17};

// A roster line, in its own coordinates.
constexpr int kFoldedH = 55;
constexpr int kScrollStep = 29;
constexpr Rect kFrame = {4, 2, 64, 54};
constexpr Rect kLineName = {70, 4, 117, 20};
constexpr Rect kRoute = {70, 24, 192, 18};
constexpr Rect kAction = {70, 41, 192, 18};
constexpr Rect kEarningsBox = {201, 6, 47, 13};
constexpr Rect kEarnings = {195, 4, 49, 17};
constexpr Rect kCoin = {187, 7, 12, 12};
constexpr Rect kReset = {250, 7, 14, 14};
constexpr int kSelectionX = 3;    // where the picked line's light starts
constexpr int kPictureW = 62;     // of the frame's opening
constexpr int kShadowH = 5;
constexpr int kSlots = 4;         // of abilities, and of guards

// A merchant viewed alone. What heads it is placed as a roster line's is, from
// the top of the list; what lies from Embark down rides the bottom of a taller
// canvas.
constexpr Band kSingleStretch = {420, 500};
constexpr Rect kSingleEarnings = {195, 6, 50, 17};
constexpr Rect kSingleReset = {250, 8, 14, 14};
constexpr Rect kCarriedHeading = {70, 66, 185, 17};
constexpr Rect kCarried = {1, 83, 268, 61};
constexpr Rect kDrop = {28, 144, 25, 23};
constexpr Rect kDropLabel = {54, 147, 203, 17};
constexpr Rect kOrderHeading = {6, 185, 232, 17};
constexpr Rect kOrderCargo = {1, 199, 268, 61};
constexpr Rect kRoutesHeading = {16, 289, 241, 17};
constexpr Rect kRoutes = {41, 322, 254, 150};
constexpr int kRouteRowH = 19;
constexpr int kRouteLightH = 17;
constexpr Rect kEmbark = {28, 490, 24, 23};
constexpr Rect kEmbarkLabel = {54, 494, 200, 17};
constexpr Rect kClear = {28, 521, 24, 23};
constexpr Rect kClearLabel = {54, 526, 200, 17};
// Its footer, in panel coordinates.
constexpr Rect kSingleCenter = {27, 622, 26, 27};
constexpr Rect kSingleCenterLabel = {55, 628, 100, 17};
constexpr Rect kBack = {28, 662, 24, 23};
constexpr Rect kBackLabel = {54, 662, 200, 17};

// The strip of abilities and guards, below the cargo of an unfolded line.
constexpr int kCargoY = 58;
// The cargo squares: one for each unit the transporter can carry.
constexpr int kSlotX = 7, kSlotY = 65, kSlotStepX = 26, kSlotStepY = 29;
constexpr int kSlotsPerRow = 10;
constexpr int kStripGap = 4;
constexpr int kAbilityX = 3, kAbilityStep = 28;  // 3, 31, 59, 87
constexpr int kGuardX = 151, kGuardStep = 26;

/// A square of a cargo grid: ten to a row, from the grid's corner.
Rect cargo_slot(int x, int y, int i) {
    return {x + 5 + i % kSlotsPerRow * kSlotStepX, y + 3 + i / kSlotsPerRow * kSlotStepY, 23, 23};
}

int cargo_height(int capacity) { return 28 * (capacity / 5 + 1) + 3; }

Rect shifted(const Rect& r, int dx, int dy) { return {r.x + dx, r.y + dy, r.w, r.h}; }

Rect ability_rect(const Rect& line, int strip_y, int i) {
    static constexpr int kX[kSlots] = {3, 30, 58, 86};
    return {line.x + kX[i], line.y + strip_y, 25, 23};
}

Rect guard_rect(const Rect& line, int strip_y, int i) {
    return {line.x + kGuardX + i * kGuardStep, line.y + strip_y - 3, 20, 31};
}

/// A picture at its own size.
void blit(SDL_Renderer* renderer, render::SpriteCache& sprites, const std::string& id, int x,
          int y) {
    if (const render::Texture* texture = sprites.get(id)) {
        SDL_Rect dst{x, y, 0, 0};
        SDL_QueryTexture(texture->handle(), nullptr, nullptr, &dst.w, &dst.h);
        SDL_RenderCopy(renderer, texture->handle(), nullptr, &dst);
    }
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

}  // namespace

MerchantPanel::MerchantPanel(const data::DataRegistry& registry, render::SpriteCache& sprites,
                             audio::AudioSystem& audio)
    : registry_(&registry), sprites_(&sprites), audio_(&audio) {}

void MerchantPanel::set_candidates(std::vector<CandidateRow> rows, int price) {
    candidates_ = std::move(rows);
    price_ = price;
    const bool listed =
        std::any_of(candidates_.begin(), candidates_.end(),
                    [&](const CandidateRow& row) { return row.candidate == candidate_; });
    if (!listed) candidate_ = -1;
}

void MerchantPanel::set_roster(std::vector<RosterRow> rows) {
    roster_ = std::move(rows);
    // The first line is picked until another is.
    if (!roster_.empty() &&
        std::none_of(roster_.begin(), roster_.end(),
                     [&](const RosterRow& row) { return row.merchant == selected_; }))
        selected_ = roster_.front().merchant;
    set_scroll();
    if (view_ != View::Single) return;
    const RosterRow* row = single();
    if (!row) view_ = View::Roster;
    else if (picked_cargo_ >= static_cast<int>(row->cargo.size())) picked_cargo_ = -1;
}

void MerchantPanel::set_routes(std::vector<std::string> routes) {
    routes_ = std::move(routes);
    set_scroll();
}

void MerchantPanel::show(View view) {
    view_ = view;
    pressed_ = {};
}

void MerchantPanel::open_single(int merchant) {
    selected_ = merchant;
    picked_cargo_ = -1;
    view_ = View::Single;
    const RosterRow* row = single();
    if (!row) {
        view_ = View::Roster;
        return;
    }
    picked_route_ = row->route_name;
    route_scroll_.reset();
    set_scroll();
}

const RosterRow* MerchantPanel::single() const {
    for (const RosterRow& row : roster_)
        if (row.merchant == selected_) return &row;
    return nullptr;
}

Rect MerchantPanel::routes_rect() const {
    Rect r = shifted(kRoutes, bounds_.x, bounds_.y + kListY);
    r.h += extra_h_;
    return r;
}

MerchantPanel::Button MerchantPanel::single_button_at(int x, int y) const {
    const int left = bounds_.x, top = bounds_.y + kListY, low = bounds_.y + extra_h_;
    const auto head = [&](const Rect& r) { return shifted(r, left, top).contains(x, y); };
    const auto lower = [&](const Rect& r) {
        return shifted(r, left, top + extra_h_).contains(x, y);
    };
    const auto foot = [&](const Rect& r) { return shifted(r, left, low).contains(x, y); };
    if (foot(kSingleCenter)) return Button::Center;
    if (foot(kBack)) return Button::ShowRoster;
    if (lower(kEmbark)) return Button::Embark;
    if (lower(kClear)) return Button::ClearOrders;
    if (head(kSingleReset)) return Button::Reset;
    if (head(kAction)) return Button::ActionBox;
    if (head(kRoute)) return Button::RouteBox;
    if (head(kDrop)) return Button::Drop;
    return Button::None;
}

void MerchantPanel::layout(Rect window_bounds) {
    extra_h_ = std::max(0, window_bounds.h - kBaseH);
    bounds_ = {0, kTopBarH, kW, kH + extra_h_};
    set_scroll();
}

Rect MerchantPanel::candidate_rect(std::size_t index) const {
    return {bounds_.x, bounds_.y + kListY + static_cast<int>(index) * kRowH, kRowW, kRowH};
}

Rect MerchantPanel::list_rect() const {
    return {bounds_.x, bounds_.y + kListY, kRowW, kListH + extra_h_};
}

int MerchantPanel::line_height(const RosterRow& row) const {
    if (!unfolded_) return kFoldedH;
    return 29 * (row.capacity / 5 + 1) + 108;
}

Rect MerchantPanel::line_rect(std::size_t index) const {
    const Rect list = list_rect();
    int y = list.y - scroll_.offset();
    for (std::size_t i = 0; i < index; ++i) y += line_height(roster_[i]);
    return {list.x, y, kRowW, line_height(roster_[index])};
}

void MerchantPanel::set_scroll() {
    int height = 0;
    for (const RosterRow& row : roster_) height += line_height(row);
    if (!roster_.empty()) height += kShadowH;
    scroll_.set(list_rect(), height, kScrollStep);
    route_scroll_.set(routes_rect(), static_cast<int>(routes_.size()) * kRouteRowH, kRouteRowH);
}

MerchantPanel::Hit MerchantPanel::button_at(int x, int y) const {
    const int left = bounds_.x, low = bounds_.y + extra_h_;
    const auto on = [&](const Rect& r) { return shifted(r, left, low).contains(x, y); };
    if (view_ == View::Hire) {
        if (on(kHireButton)) return {Button::Hire};
        if (on(kShowRosterButton)) return {Button::ShowRoster};
        return {};
    }
    if (view_ == View::Single) return {single_button_at(x, y), selected_};
    if (!roster_.empty()) {
        if (on(kFoldAllButton)) return {Button::FoldAll};
        if (on(kCenterButton)) return {Button::Center};
        if (on(kOrdersButton)) return {Button::Orders};
    }
    if (on(kNewButton)) return {Button::NewMerchant};
    if (!list_rect().contains(x, y)) return {};
    for (std::size_t i = 0; i < roster_.size(); ++i) {
        const Rect line = line_rect(i);
        if (shifted(kReset, line.x, line.y).contains(x, y))
            return {Button::Reset, roster_[i].merchant};
        // Only the picked line's boxes can be clicked.
        if (roster_[i].merchant != selected_) continue;
        if (unfolded_ && shifted(kAction, line.x, line.y).contains(x, y))
            return {Button::ActionBox, roster_[i].merchant};
        if (shifted(kRoute, line.x, line.y).contains(x, y))
            return {Button::RouteBox, roster_[i].merchant};
    }
    return {};
}

void MerchantPanel::click(const Hit& hit) {
    switch (hit.button) {
        case Button::Hire:
            if (on_hire) on_hire(candidate_);
            break;
        case Button::ShowRoster:
            view_ = View::Roster;
            break;
        case Button::NewMerchant:
            view_ = View::Hire;
            break;
        case Button::FoldAll:
            unfolded_ = !unfolded_;
            set_scroll();
            break;
        case Button::Center:
            if (selected_ >= 0 && on_center) on_center(selected_);
            break;
        case Button::Orders:
            if (selected_ >= 0) open_single(selected_);
            break;
        case Button::Reset:
            if (on_reset) on_reset(hit.merchant);
            break;
        case Button::RouteBox:
            if (on_route) on_route(hit.merchant);
            break;
        case Button::ActionBox:
            if (on_destination) on_destination(hit.merchant);
            break;
        case Button::Embark:
            if (!picked_route_.empty() && on_embark) on_embark(selected_, picked_route_);
            break;
        case Button::ClearOrders:
            if (on_clear) on_clear(selected_);
            break;
        case Button::Drop: {
            const RosterRow* row = single();
            if (!row || picked_cargo_ < 0 ||
                picked_cargo_ >= static_cast<int>(row->cargo.size()))
                break;
            const RouteIcon unit = row->cargo[static_cast<std::size_t>(picked_cargo_)];
            picked_cargo_ = -1;
            if (on_drop) on_drop(selected_, unit.id, unit.mark == GoodMark::Selling);
            break;
        }
        case Button::None:
            break;
    }
}

bool MerchantPanel::handle_event(const SDL_Event& e) {
    if (view_ == View::Roster && scroll_.handle_event(e, *audio_)) return true;
    if (view_ == View::Single && route_scroll_.handle_event(e, *audio_)) return true;
    if (e.type == SDL_MOUSEWHEEL)
        return bounds_.contains(e.wheel.mouseX, e.wheel.mouseY);
    if (e.type == SDL_MOUSEMOTION) return bounds_.contains(e.motion.x, e.motion.y);

    if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT) {
        const int x = e.button.x, y = e.button.y;
        if (!bounds_.contains(x, y)) return false;
        const Hit hit = button_at(x, y);
        if (hit.button != Button::None) {
            pressed_ = hit;
            audio_->button_down();
            return true;
        }
        if (view_ == View::Hire) {
            for (std::size_t i = 0; i < candidates_.size(); ++i)
                if (candidate_rect(i).contains(x, y)) candidate_ = candidates_[i].candidate;
        } else if (view_ == View::Single) {
            const Rect list = route_scroll_.box();
            if (list.contains(x, y)) {
                const int i = (y - list.y + route_scroll_.offset()) / kRouteRowH;
                if (i < static_cast<int>(routes_.size())) {
                    picked_route_ = routes_[static_cast<std::size_t>(i)];
                    audio_->play(audio::Cue::ListRow);
                }
            }
            if (const RosterRow* row = single())
                for (std::size_t i = 0; i < row->cargo.size(); ++i)
                    if (cargo_slot(bounds_.x + kCarried.x, bounds_.y + kListY + kCarried.y,
                                   static_cast<int>(i)).contains(x, y))
                        picked_cargo_ = static_cast<int>(i);
        } else if (list_rect().contains(x, y)) {
            for (std::size_t i = 0; i < roster_.size(); ++i)
                if (line_rect(i).contains(x, y)) selected_ = roster_[i].merchant;
        }
        return true;
    }

    if (e.type == SDL_MOUSEBUTTONUP && e.button.button == SDL_BUTTON_LEFT) {
        const Hit pressed = std::exchange(pressed_, {});
        if (pressed.button == Button::None) return false;
        const Hit hit = button_at(e.button.x, e.button.y);
        if (hit.button != pressed.button || hit.merchant != pressed.merchant) return true;
        audio_->button_up();
        click(hit);
        return true;
    }
    return false;
}

std::string MerchantPanel::hint(int x, int y) const {
    if (!bounds_.contains(x, y)) return {};
    const auto text = [&](const char* key) {
        return registry_->text(std::string("merc.hint.") + key, "");
    };
    const auto pair = [&](const char* first, const char* second) {
        return text(first) + "\n" + text(second);
    };
    const auto ability = [](const AbilityEntry& entry) {
        return entry.name + "\n" + entry.description;
    };

    switch (button_at(x, y).button) {
        case Button::Hire: return text("hire");
        case Button::ShowRoster: return text("shme");
        case Button::FoldAll: return text("fold");
        case Button::Center: return text("cent");
        case Button::Orders: return text("orde");
        case Button::NewMerchant: return text("newm");
        case Button::Reset: return text("rese");
        case Button::RouteBox: return pair("rou1", "rou2");
        case Button::ActionBox: return pair("act1", "act2");
        case Button::Embark: return text("emba");
        case Button::ClearOrders: return text("idle");
        case Button::Drop: return text("drop");
        case Button::None: break;
    }

    if (view_ == View::Single) {
        const RosterRow* row = single();
        if (!row) return {};
        const int left = bounds_.x, top = bounds_.y + kListY;
        for (std::size_t i = 0; i < row->cargo.size(); ++i)
            if (cargo_slot(left + kCarried.x, top + kCarried.y, static_cast<int>(i))
                    .contains(x, y))
                return row->cargo[i].name;
        for (std::size_t i = 0; i < row->order_cargo.size(); ++i)
            if (cargo_slot(left + kOrderCargo.x, top + kOrderCargo.y, static_cast<int>(i))
                    .contains(x, y))
                return row->order_cargo[i].name;
        if (shifted(kSingleEarnings, left, top).contains(x, y)) return text("odom");
        return {};
    }

    if (view_ == View::Hire) {
        for (std::size_t i = 0; i < candidates_.size(); ++i)
            if (candidate_rect(i).contains(x, y)) return ability(candidates_[i].ability);
        return {};
    }

    if (!list_rect().contains(x, y)) return {};
    for (std::size_t i = 0; i < roster_.size(); ++i) {
        const RosterRow& row = roster_[i];
        const Rect line = line_rect(i);
        if (!line.contains(x, y)) continue;
        const auto on = [&](const Rect& r) { return shifted(r, line.x, line.y).contains(x, y); };
        if (on(kFrame)) return "Current Transporter";
        if (on(kReset)) return text("rese");
        if (on(kEarnings)) return text("odom");
        if (on(kLineName)) return text("name");
        // The route and action boxes overlap by a pixel; the lower one is on top.
        if (unfolded_ && on(kAction)) return pair("act1", "act2");
        if (on(kRoute)) return pair("rou1", "rou2");
        if (unfolded_) {
            const int strip = kCargoY + cargo_height(row.capacity) + kStripGap;
            const int count = std::min(kSlots, static_cast<int>(row.abilities.size()));
            for (int a = 0; a < count; ++a)
                if (ability_rect(line, strip, a).contains(x, y))
                    return ability(row.abilities[static_cast<std::size_t>(a)]);
            for (int g = 0; g < kSlots; ++g)
                if (guard_rect(line, strip, g).contains(x, y))
                    return g < static_cast<int>(row.guards.size())
                               ? row.guards[static_cast<std::size_t>(g)].name
                               : text("emgu");
            for (std::size_t c = 0; c < row.cargo.size(); ++c)
                if (Rect{line.x + kSlotX + static_cast<int>(c) % kSlotsPerRow * kSlotStepX,
                         line.y + kSlotY + static_cast<int>(c) / kSlotsPerRow * kSlotStepY, 23, 23}
                        .contains(x, y))
                    return row.cargo[c].name;
        }
        break;
    }
    return {};
}

void MerchantPanel::render(SDL_Renderer* renderer, FontCache& fonts) const {
    const bool alone = view_ == View::Single;
    if (const render::Texture* back =
            sprites_->get(alone ? "ui.a_ui.play.sing" : "ui.a_ui.play.back"))
        draw_heightened(renderer, back->handle(), kW, kH, bounds_.x, bounds_.y, bounds_.h,
                        alone ? kSingleStretch : kStretch);
    draw_line(renderer, fonts.get("seri", 11),
              registry_->text("merc.labl.titl", "Merchants"),
              shifted(kTitle, bounds_.x, bounds_.y), kGold, true, 1);
    if (alone) {
        render_single(renderer, fonts);
        return;
    }
    if (view_ == View::Hire)
        render_hire(renderer, fonts);
    else
        render_roster(renderer, fonts);
    // Both views close their list with the same divider, over its contents.
    const int x = bounds_.x, low = bounds_.y + extra_h_;
    blit(renderer, *sprites_, "ui.a_ui.play.decb", x + kFootDeco.x, low + kFootDeco.y);
}

void MerchantPanel::render_hire(SDL_Renderer* renderer, FontCache& fonts) const {
    const int x = bounds_.x, low = bounds_.y + extra_h_;
    for (std::size_t i = 0; i < candidates_.size(); ++i) {
        const Rect row = candidate_rect(i);
        if (candidates_[i].candidate == candidate_)
            blit_frame(renderer, *sprites_, "ui.a_ui.play.sel4", 0, {row.x, row.y, 262, kRowH});
        blit(renderer, *sprites_, "ui.a_ui.play.shad", row.x + 4, row.y);
        blit(renderer, *sprites_, "ui.a_ui.play.deco", row.x + 4, row.y + 71);
        draw_line(renderer, fonts.get("seri", 12), candidates_[i].name,
                  shifted(kName, row.x, row.y), kWhite, false, 1);
        blit(renderer, *sprites_, candidates_[i].ability.icon, row.x + kIcon.x, row.y + kIcon.y);
        draw_line(renderer, fonts.get("sans", 10), candidates_[i].ability.name,
                  shifted(kAbility, row.x, row.y), kGold, false, 1);
    }
    // As in the roster, the last divider has a shadow too.
    if (!candidates_.empty()) {
        const Rect last = candidate_rect(candidates_.size() - 1);
        blit(renderer, *sprites_, "ui.a_ui.play.shad", last.x + 4, last.y + last.h);
    }

    blit_frame(renderer, *sprites_, "ui.a_ui.play.jump", held(Button::Hire),
               shifted(kHireButton, x, low));
    std::string label = registry_->text("merc.labl.hire", "Hire Merchant  ([1] coins)");
    replace_token(label, "[1]", format_number(price_));
    render::BitmapFont* small = fonts.get("seri", 9);
    draw_line(renderer, small, label, shifted(kHireLabel, x, low), kCream, false, 1);
    blit_frame(renderer, *sprites_, "ui.a_ui.play.wast", held(Button::ShowRoster),
               shifted(kShowRosterButton, x, low));
    draw_line(renderer, small, registry_->text("merc.labl.shme", "Show Merchant Roster"),
              shifted(kShowRosterLabel, x, low), kCream, false, 1);
}

void MerchantPanel::render_roster(SDL_Renderer* renderer, FontCache& fonts) const {
    const Rect list = list_rect();
    const SDL_Rect clip = list.to_sdl();
    SDL_RenderSetClipRect(renderer, &clip);
    for (std::size_t i = 0; i < roster_.size(); ++i) {
        const Rect line = line_rect(i);
        if (line.y >= list.y + list.h || line.y + line.h <= list.y) continue;
        render_line(renderer, fonts, roster_[i], line);
    }
    // Each line's shadow falls under the divider above it; the last divider
    // has one too.
    if (!roster_.empty()) {
        const Rect last = line_rect(roster_.size() - 1);
        blit(renderer, *sprites_, "ui.a_ui.play.shad", last.x + 4, last.y + last.h);
    }
    SDL_RenderSetClipRect(renderer, nullptr);
    const render::Texture* bar = sprites_->get("ui.a_ui.stdc.vscr");
    scroll_.render_bar(renderer, bar ? bar->handle() : nullptr);

    const int x = bounds_.x, low = bounds_.y + extra_h_;
    render::BitmapFont* small = fonts.get("seri", 9);
    const auto label = [&](const Rect& box, const std::string& text) {
        draw_line(renderer, small, text, shifted(box, x, low), kCream, false, 1);
    };
    // These act on merchants, so they are hidden while there are none.
    if (!roster_.empty()) {
        // The fold art is folded, folded and held, unfolded, unfolded and held.
        blit_frame(renderer, *sprites_, "ui.a_ui.play.fold",
                   (unfolded_ ? 2 : 0) + held(Button::FoldAll),
                   shifted(kFoldAllButton, x, low));
        label(kFoldAllLabel, unfolded_ ?registry_->text("merc.labl.fold", "Fold")
                                         : registry_->text("merc.labl.unfo", "Unfold"));
        blit_frame(renderer, *sprites_, "ui.a_ui.stdc.cent", held(Button::Center),
                   shifted(kCenterButton, x, low));
        label(kCenterLabel, registry_->text("merc.labl.cent", "Center"));
        blit_frame(renderer, *sprites_, "ui.a_ui.play.orde", held(Button::Orders),
                   shifted(kOrdersButton, x, low));
        label(kOrdersLabel, registry_->text("merc.labl.orde", "Orders"));
    }

    blit_frame(renderer, *sprites_, "ui.a_ui.play.wast", held(Button::NewMerchant),
               shifted(kNewButton, x, low));
    std::string offer = candidates_.empty()
                            ? registry_->text("merc.labl.nome", "No more merchants")
                            : registry_->text("merc.labl.newm", "New Merchant  ([1] coins)");
    replace_token(offer, "[1]", format_number(price_));
    label(kNewLabel, offer);
}

void MerchantPanel::render_line(SDL_Renderer* renderer, FontCache& fonts, const RosterRow& row,
                                const Rect& line) const {
    const Rect list = list_rect();
    const auto at = [&](const Rect& r) { return shifted(r, line.x, line.y); };

    if (row.merchant == selected_) {
        // The light is taller than the line, so it is held to the line.
        SDL_Rect clip = list.to_sdl();
        const SDL_Rect own = line.to_sdl();
        SDL_IntersectRect(&own, &clip, &clip);
        SDL_RenderSetClipRect(renderer, &clip);
        blit(renderer, *sprites_, "ui.a_ui.play.sel4", line.x + kSelectionX, line.y);
        const SDL_Rect whole = list.to_sdl();
        SDL_RenderSetClipRect(renderer, &whole);
    }

    // The picture lies under the dividers, which run the line's whole width.
    render_head(renderer, fonts, row, line.x, line.y, row.merchant == selected_);
    blit(renderer, *sprites_, "ui.a_ui.play.shad", line.x + 4, line.y);
    blit(renderer, *sprites_, "ui.a_ui.play.deco", line.x + 4, line.y + line.h - 10);
    blit(renderer, *sprites_, "ui.a_ui.play.wind", line.x + kEarningsBox.x,
         line.y + kEarningsBox.y);
    blit(renderer, *sprites_, "ui.a_ui.stdc.coin", line.x + kCoin.x, line.y + kCoin.y);
    if (render::BitmapFont* font = fonts.get("clea", 8)) {
        Rect box = at(kEarnings);
        const int width = font->measure_text(row.earnings.c_str());
        box.x += box.w - width;
        box.w = width;
        draw_line(renderer, font, row.earnings, box, kWhite, false, 1);
    }
    blit_frame(renderer, *sprites_, "ui.a_ui.play.rese", held(Button::Reset, row.merchant),
               at(kReset));

    // A folded line ends above its divider, with no room for the action.
    if (!unfolded_) return;
    render_cargo(renderer, row.cargo, row.capacity, line.x + kSlotX - 5, line.y + kSlotY - 3);
    const int strip = kCargoY + cargo_height(row.capacity) + kStripGap;
    const int count = std::min(kSlots, static_cast<int>(row.abilities.size()));
    for (int i = 0; i < count; ++i) {
        const Rect box = ability_rect(line, strip, i);
        blit(renderer, *sprites_, row.abilities[static_cast<std::size_t>(i)].icon, box.x, box.y);
    }
    for (int i = 0; i < kSlots; ++i) {
        const Rect frame = guard_rect(line, strip, i);
        blit(renderer, *sprites_, "ui.a_ui.play.guaf", frame.x, frame.y);
        blit(renderer, *sprites_,
             i < static_cast<int>(row.guards.size())
                 ? row.guards[static_cast<std::size_t>(i)].icon
                 : std::string("ui.d_ui.guar.slot"),
             frame.x + 3, frame.y + 2);
    }
}

void MerchantPanel::render_cargo(SDL_Renderer* renderer, const std::vector<RouteIcon>& cargo,
                                 int capacity, int x, int y, int picked) const {
    const int slots = std::max(capacity, static_cast<int>(cargo.size()));
    for (int i = 0; i < slots; ++i) {
        const Rect box = cargo_slot(x, y, i);
        blit(renderer, *sprites_, "ui.a_ui.play.slot", box.x, box.y);
        if (i >= static_cast<int>(cargo.size())) continue;
        const RouteIcon& unit = cargo[static_cast<std::size_t>(i)];
        blit(renderer, *sprites_, unit.icon, box.x, box.y);
        // A frame over the picture's own white one.
        const char* frame = nullptr;
        if (unit.mark == GoodMark::Selling)
            frame = i == picked ? "ui.d_ui.comm._sfs" : "ui.d_ui.comm._fsl";
        else if (unit.mark == GoodMark::Buying || i == picked)
            frame = "ui.d_ui.comm._sel";
        if (frame) blit(renderer, *sprites_, frame, box.x, box.y);
    }
}

void MerchantPanel::render_head(SDL_Renderer* renderer, FontCache& fonts, const RosterRow& row,
                                int x, int y, bool boxes) const {
    blit(renderer, *sprites_, "ui.a_ui.play.fra2", x + kFrame.x, y + kFrame.y);
    if (const render::Texture* picture = sprites_->get(row.picture)) {
        // Centred in the frame's opening.
        int w = 0;
        SDL_QueryTexture(picture->handle(), nullptr, nullptr, &w, nullptr);
        blit(renderer, *sprites_, row.picture, x + kFrame.x + 1 + (kPictureW - w) / 2,
             y + kFrame.y + 1);
    }
    // A long name is set smaller so that it stops short of the coin.
    draw_clipped_line(renderer, fit_width(fonts, "seri", 11, row.name, kLineName.w), row.name,
                      shifted(kLineName, x, y), kCream, false, 1);

    render::BitmapFont* text = fonts.get("sans", 10);
    // Words sit in boxes only where they can be clicked.
    const auto boxed = [&](const Rect& box, const std::string& words) {
        if (boxes)
            blit_frame(renderer, *sprites_, "ui.a_ui.play.actb", 0, shifted(box, x, y));
        draw_clipped_line(renderer, text, words, shifted(box, x, y), kWhite, false, 1);
    };
    boxed(kRoute, row.route);
    if (unfolded_ || view_ == View::Single) boxed(kAction, row.action);
}

void MerchantPanel::render_single(SDL_Renderer* renderer, FontCache& fonts) const {
    const RosterRow* row = single();
    if (!row) return;
    const int x = bounds_.x, top = bounds_.y + kListY, low = bounds_.y + extra_h_;
    render::BitmapFont* small = fonts.get("seri", 9);
    const auto label = [&](const Rect& box, int dy, const std::string& words) {
        draw_line(renderer, small, words, shifted(box, x, dy), kCream, false, 1);
    };

    render_head(renderer, fonts, *row, x, top, true);
    if (render::BitmapFont* font = fonts.get("clea", 8)) {
        Rect box = shifted(kSingleEarnings, x, top);
        const int width = font->measure_text(row->earnings.c_str());
        box.x += box.w - width;
        box.w = width;
        draw_line(renderer, font, row->earnings, box, kWhite, false, 1);
    }
    blit_frame(renderer, *sprites_, "ui.a_ui.play.sres", held(Button::Reset, selected_),
               shifted(kSingleReset, x, top));

    const auto heading = [&](const Rect& box, const std::string& words) {
        draw_line(renderer, fonts.get("sans", 10), words, shifted(box, x, top), kWhite, false,
                  1);
    };
    heading(kCarriedHeading, row->carried_heading);
    render_cargo(renderer, row->cargo, row->capacity, x + kCarried.x, top + kCarried.y,
                 picked_cargo_);
    blit_frame(renderer, *sprites_, "ui.a_ui.play.drop", held(Button::Drop, selected_),
               shifted(kDrop, x, top));
    label(kDropLabel, top, registry_->text("merc.labl.drop", "Drop Unit"));
    if (!row->order_heading.empty()) {
        heading(kOrderHeading, row->order_heading);
        render_cargo(renderer, row->order_cargo, static_cast<int>(row->order_cargo.size()),
                     x + kOrderCargo.x, top + kOrderCargo.y);
    }

    draw_line(renderer, fonts.get("seri", 11),
              registry_->text("merc.labl.rore", "Route Repertoire"),
              shifted(kRoutesHeading, x, top), kWhite, true, 1);
    const Rect list = routes_rect();
    const SDL_Rect clip = list.to_sdl();
    SDL_RenderSetClipRect(renderer, &clip);
    for (std::size_t i = 0; i < routes_.size(); ++i) {
        const Rect row_box{
            list.x, list.y + static_cast<int>(i) * kRouteRowH - route_scroll_.offset(), list.w,
            kRouteRowH};
        if (routes_[i] == picked_route_) {
            blit(renderer, *sprites_, "ui.a_ui.stdc.sele", row_box.x,
                 row_box.y + (row_box.h - kRouteLightH) / 2);
        }
        draw_line(renderer, fonts.get("sans", 10), routes_[i], row_box, kWhite, false, 1);
    }
    SDL_RenderSetClipRect(renderer, nullptr);
    const render::Texture* bar = sprites_->get("ui.a_ui.stdc.vscr");
    route_scroll_.render_bar(renderer, bar ? bar->handle() : nullptr);

    blit_frame(renderer, *sprites_, "ui.a_ui.play.wast", held(Button::Embark, selected_),
               shifted(kEmbark, x, top + extra_h_));
    label(kEmbarkLabel, top + extra_h_, registry_->text("merc.labl.emba", "Embark on Route"));
    blit_frame(renderer, *sprites_, "ui.a_ui.play.wast", held(Button::ClearOrders, selected_),
               shifted(kClear, x, top + extra_h_));
    label(kClearLabel, top + extra_h_, registry_->text("merc.labl.idle", "Clear Orders"));

    blit_frame(renderer, *sprites_, "ui.a_ui.stdc.cent", held(Button::Center, selected_),
               shifted(kSingleCenter, x, low));
    label(kSingleCenterLabel, low, registry_->text("merc.labl.cent", "Center"));
    blit_frame(renderer, *sprites_, "ui.a_ui.play.wast", held(Button::ShowRoster, selected_),
               shifted(kBack, x, low));
    label(kBackLabel, low, registry_->text("merc.labl.shme", "Show Merchant Roster"));
}

}  // namespace opente::ui
