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

// In panel coordinates. The footer moves down on a taller canvas.
constexpr Rect kTitle = {16, 15, 241, 25};
constexpr int kListY = 57;
constexpr int kRowW = 296;
constexpr int kRowH = 81;
constexpr Rect kName = {9, 15, 168, 20};
constexpr Rect kIcon = {9, 40, 25, 23};
constexpr Rect kAbility = {40, 45, 233, 17};
constexpr Rect kFootShade = {4, 553, 261, 5};
constexpr Rect kFootDeco = {4, 593, 266, 25};
constexpr Rect kHireButton = {28, 626, 31, 29};
constexpr Rect kHireLabel = {61, 632, 193, 17};

Rect shifted(const Rect& r, int dx, int dy) { return {r.x + dx, r.y + dy, r.w, r.h}; }

void blit(SDL_Renderer* renderer, render::SpriteCache& sprites, const std::string& id,
          const Rect& box) {
    if (const render::Texture* texture = sprites.get(id)) {
        const SDL_Rect dst = box.to_sdl();
        SDL_RenderCopy(renderer, texture->handle(), nullptr, &dst);
    }
}

}  // namespace

MerchantPanel::MerchantPanel(const data::DataRegistry& registry, render::SpriteCache& sprites,
                             audio::AudioSystem& audio)
    : registry_(&registry), sprites_(&sprites), audio_(&audio) {}

void MerchantPanel::set_candidates(std::vector<CandidateRow> rows, int price) {
    rows_ = std::move(rows);
    price_ = price;
    const bool listed = std::any_of(rows_.begin(), rows_.end(), [&](const CandidateRow& row) {
        return row.candidate == selected_;
    });
    if (!listed) selected_ = -1;
}

void MerchantPanel::layout(Rect window_bounds) {
    extra_h_ = std::max(0, window_bounds.h - kBaseH);
    bounds_ = {0, kTopBarH, kW, kH + extra_h_};
}

Rect MerchantPanel::row_rect(std::size_t index) const {
    return {bounds_.x, bounds_.y + kListY + static_cast<int>(index) * kRowH, kRowW, kRowH};
}

bool MerchantPanel::handle_event(const SDL_Event& e) {
    if (e.type == SDL_MOUSEWHEEL)
        return bounds_.contains(e.wheel.mouseX, e.wheel.mouseY);
    if (e.type == SDL_MOUSEMOTION) return bounds_.contains(e.motion.x, e.motion.y);

    const Rect button = shifted(kHireButton, bounds_.x, bounds_.y + extra_h_);
    if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT) {
        const int x = e.button.x, y = e.button.y;
        if (!bounds_.contains(x, y)) return false;
        if (button.contains(x, y)) {
            pressed_ = true;
            audio_->button_down();
            return true;
        }
        for (std::size_t i = 0; i < rows_.size(); ++i)
            if (row_rect(i).contains(x, y)) selected_ = rows_[i].candidate;
        return true;
    }

    if (e.type == SDL_MOUSEBUTTONUP && e.button.button == SDL_BUTTON_LEFT) {
        if (!std::exchange(pressed_, false)) return false;
        if (!button.contains(e.button.x, e.button.y)) return true;
        audio_->button_up();
        if (on_hire) on_hire(selected_);
        return true;
    }
    return false;
}

void MerchantPanel::render(SDL_Renderer* renderer, FontCache& fonts) const {
    if (const render::Texture* back = sprites_->get("ui.a_ui.play.back"))
        draw_heightened(renderer, back->handle(), kW, kH, bounds_.x, bounds_.y, bounds_.h,
                        kStretch);

    const int x = bounds_.x, y = bounds_.y, low = bounds_.y + extra_h_;
    draw_line(renderer, fonts.get("seri", 11),
              registry_->text("merc.labl.titl", "Merchants"), shifted(kTitle, x, y), kGold,
              true, 1);

    for (std::size_t i = 0; i < rows_.size(); ++i) {
        const Rect row = row_rect(i);
        if (rows_[i].candidate == selected_) {
            if (const render::Texture* light = sprites_->get("ui.a_ui.play.sel4")) {
                const SDL_Rect src{0, 0, 262, kRowH};
                const SDL_Rect dst{row.x, row.y, 262, kRowH};
                SDL_RenderCopy(renderer, light->handle(), &src, &dst);
            }
        }
        blit(renderer, *sprites_, "ui.a_ui.play.shad", {row.x + 4, row.y, 261, 5});
        blit(renderer, *sprites_, "ui.a_ui.play.deco", {row.x + 4, row.y + 71, 261, 10});
        draw_line(renderer, fonts.get("seri", 12), rows_[i].name, shifted(kName, row.x, row.y),
                  kWhite, false, 1);
        blit(renderer, *sprites_, rows_[i].icon, shifted(kIcon, row.x, row.y));
        draw_line(renderer, fonts.get("sans", 10), rows_[i].ability,
                  shifted(kAbility, row.x, row.y), kGold, false, 1);
    }

    blit(renderer, *sprites_, "ui.a_ui.play.shad", shifted(kFootShade, x, low));
    blit(renderer, *sprites_, "ui.a_ui.play.decb", shifted(kFootDeco, x, low));
    if (const render::Texture* button = sprites_->get("ui.a_ui.play.jump")) {
        // The art holds the normal and pressed frames side by side.
        const SDL_Rect src{pressed_ ? kHireButton.w : 0, 0, kHireButton.w, kHireButton.h};
        const SDL_Rect dst = shifted(kHireButton, x, low).to_sdl();
        SDL_RenderCopy(renderer, button->handle(), &src, &dst);
    }
    std::string label = registry_->text("merc.labl.hire", "Hire Merchant  ([1] coins)");
    replace_token(label, "[1]", format_number(price_));
    draw_line(renderer, fonts.get("seri", 9), label, shifted(kHireLabel, x, low), kCream,
              false, 1);
}

}  // namespace opente::ui
