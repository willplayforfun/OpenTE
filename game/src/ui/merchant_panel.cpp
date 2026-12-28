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

// The strip of abilities and guards, below the cargo of an unfolded line.
constexpr int kCargoY = 58;
// The cargo squares: one for each unit the transporter can carry.
constexpr int kSlotX = 7, kSlotY = 65, kSlotStepX = 26, kSlotStepY = 29;
constexpr int kSlotsPerRow = 10;
constexpr int kStripGap = 4;
constexpr int kAbilityX = 3, kAbilityStep = 28;  // 3, 31, 59, 87
constexpr int kGuardX = 151, kGuardStep = 26;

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
    set_scroll();
}

void MerchantPanel::show(View view) {
    view_ = view;
    pressed_ = {};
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
}

MerchantPanel::Hit MerchantPanel::button_at(int x, int y) const {
    const int left = bounds_.x, low = bounds_.y + extra_h_;
    const auto on = [&](const Rect& r) { return shifted(r, left, low).contains(x, y); };
    if (view_ == View::Hire) {
        if (on(kHireButton)) return {Button::Hire};
        if (on(kShowRosterButton)) return {Button::ShowRoster};
        return {};
    }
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
        // Giving orders and a financial history are not available yet.
        case Button::Orders:
        case Button::Reset:
        case Button::None:
            break;
    }
}

bool MerchantPanel::handle_event(const SDL_Event& e) {
    if (view_ == View::Roster && scroll_.handle_event(e, *audio_)) return true;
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
        case Button::None: break;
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
                if (guard_rect(line, strip, g).contains(x, y)) return text("emgu");
        }
        break;
    }
    return {};
}

void MerchantPanel::render(SDL_Renderer* renderer, FontCache& fonts) const {
    if (const render::Texture* back = sprites_->get("ui.a_ui.play.back"))
        draw_heightened(renderer, back->handle(), kW, kH, bounds_.x, bounds_.y, bounds_.h,
                        kStretch);
    draw_line(renderer, fonts.get("seri", 11),
              registry_->text("merc.labl.titl", "Merchants"),
              shifted(kTitle, bounds_.x, bounds_.y), kGold, true, 1);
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
    blit(renderer, *sprites_, "ui.a_ui.play.fra2", line.x + kFrame.x, line.y + kFrame.y);
    if (const render::Texture* picture = sprites_->get(row.picture)) {
        // Centred in the frame's opening.
        int w = 0;
        SDL_QueryTexture(picture->handle(), nullptr, nullptr, &w, nullptr);
        blit(renderer, *sprites_, row.picture,
             line.x + kFrame.x + 1 + (kPictureW - w) / 2, line.y + kFrame.y + 1);
    }
    blit(renderer, *sprites_, "ui.a_ui.play.shad", line.x + 4, line.y);
    blit(renderer, *sprites_, "ui.a_ui.play.deco", line.x + 4, line.y + line.h - 10);

    draw_line(renderer, fonts.get("seri", 11), row.name, at(kLineName), kCream, false, 1);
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

    render::BitmapFont* text = fonts.get("sans", 10);
    // Only the picked line's words sit in boxes, as only they can be clicked.
    const auto boxed = [&](const Rect& box, const std::string& words) {
        if (row.merchant == selected_)
            blit_frame(renderer, *sprites_, "ui.a_ui.play.actb", 0, at(box));
        draw_line(renderer, text, words, at(box), kWhite, false, 1);
    };
    boxed(kRoute, row.route);

    // A folded line ends above its divider, with no room for the action.
    if (!unfolded_) return;
    boxed(kAction, row.action);
    for (int i = 0; i < row.capacity; ++i)
        blit(renderer, *sprites_, "ui.a_ui.play.slot", line.x + kSlotX + i % kSlotsPerRow * kSlotStepX,
             line.y + kSlotY + i / kSlotsPerRow * kSlotStepY);
    const int strip = kCargoY + cargo_height(row.capacity) + kStripGap;
    const int count = std::min(kSlots, static_cast<int>(row.abilities.size()));
    for (int i = 0; i < count; ++i) {
        const Rect box = ability_rect(line, strip, i);
        blit(renderer, *sprites_, row.abilities[static_cast<std::size_t>(i)].icon, box.x, box.y);
    }
    for (int i = 0; i < kSlots; ++i) {
        const Rect frame = guard_rect(line, strip, i);
        blit(renderer, *sprites_, "ui.a_ui.play.guaf", frame.x, frame.y);
        blit(renderer, *sprites_, "ui.d_ui.guar.slot", frame.x + 3, frame.y + 2);
    }
}

}  // namespace opente::ui
