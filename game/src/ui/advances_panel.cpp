#include "ui/advances_panel.h"

#include <algorithm>
#include <utility>

#include "render/font.h"
#include "render/font_cache.h"
#include "ui/palette.h"
#include "ui/scaling.h"
#include "ui/sprite_draw.h"
#include "ui/text_layout.h"

namespace opente::ui {

namespace {

constexpr int kTopBarH = 20;
constexpr int kW = 306;
constexpr int kH = 696;
constexpr int kRowH = 17;
constexpr int kRowW = 194;

// Rows of the background, inside the owned list, that repeat on a taller canvas.
constexpr Band kStretch = {266, 356};

// In panel coordinates. What is below the owned list moves down with it.
constexpr Rect kTitle = {16, 15, 241, 25};
constexpr Rect kSaleHead = {38, 74, 195, 16};
constexpr Rect kSaleList = {38, 96, 256, 86};
constexpr Rect kBuyButton = {47, 186, 24, 24};
constexpr Rect kBuyLabel = {75, 190, 150, 16};
constexpr Rect kOwnedHead = {38, 235, 195, 16};
constexpr Rect kOwnedList = {38, 256, 256, 117};
constexpr Rect kLicenseButton = {47, 376, 24, 24};
constexpr Rect kLicenseLabel = {75, 379, 150, 16};
constexpr Rect kName = {16, 443, 238, 16};
// The scrollbar stands at the right of this box, beyond the art's recess, which
// the text keeps inside.
constexpr Rect kText = {16, 465, 281, 190};
constexpr int kTextWidth = 232;
// The owned list's height when there is no License button under it: down to the
// bottom of its recess.
constexpr int kOwnedFullH = 145;

}  // namespace

AdvancesPanel::AdvancesPanel(const data::DataRegistry& registry,
                             render::SpriteCache& sprites, audio::AudioSystem& audio)
    : registry_(&registry), sprites_(&sprites), audio_(&audio) {}

void AdvancesPanel::set_rows(std::vector<AdvanceRow> for_sale, std::vector<AdvanceRow> owned) {
    for_sale_ = std::move(for_sale);
    owned_ = std::move(owned);
    if (!selected()) {
        selected_id_.clear();
        detail_ = {};
    }
    place_lists();
}

void AdvancesPanel::layout(Rect window_bounds) {
    extra_h_ = std::max(0, window_bounds.h - kBaseH);
    bounds_ = {0, kTopBarH, kW, kH + extra_h_};
    buy_rect_ = shifted(kBuyButton, bounds_.x, bounds_.y);
    license_rect_ = shifted(kLicenseButton, bounds_.x, bounds_.y + extra_h_);
    place_lists();
}

void AdvancesPanel::place_lists() {
    sale_area_.set(shifted(kSaleList, bounds_.x, bounds_.y),
                   static_cast<int>(for_sale_.size()) * kRowH, kRowH);
    Rect owned = shifted(kOwnedList, bounds_.x, bounds_.y);
    const AdvanceRow* row = selected();
    if (!row || !row->can_license) owned.h = kOwnedFullH;
    owned.h += extra_h_;
    owned_area_.set(owned, static_cast<int>(owned_.size()) * kRowH, kRowH);
}

const AdvanceRow* AdvancesPanel::selected() const {
    for (const auto* rows : {&for_sale_, &owned_})
        for (const AdvanceRow& row : *rows)
            if (row.id == selected_id_) return &row;
    return nullptr;
}

void AdvancesPanel::select(const std::string& id) {
    selected_id_ = id;
    detail_ = describe ? describe(id) : AdvanceDetail{};
    text_area_.reset();
    place_lists();  // the License button may have come or gone
}

bool AdvancesPanel::handle_event(const SDL_Event& e) {
    if (sale_area_.handle_event(e, *audio_) || owned_area_.handle_event(e, *audio_) ||
        text_area_.handle_event(e, *audio_))
        return true;

    if (e.type == SDL_MOUSEWHEEL)
        return bounds_.contains(e.wheel.mouseX, e.wheel.mouseY);
    if (e.type == SDL_MOUSEMOTION) return bounds_.contains(e.motion.x, e.motion.y);

    if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT) {
        const int x = e.button.x, y = e.button.y;
        if (!bounds_.contains(x, y)) return false;
        const AdvanceRow* row = selected();
        if (row && row->can_buy && buy_rect_.contains(x, y)) pressed_ = Button::Purchase;
        if (row && row->can_license && license_rect_.contains(x, y)) pressed_ = Button::License;
        if (pressed_ != Button::None) {
            audio_->button_down();
            return true;
        }
        const std::pair<const ScrollArea*, const std::vector<AdvanceRow>*> lists[] = {
            {&sale_area_, &for_sale_}, {&owned_area_, &owned_}};
        for (const auto& [area, rows] : lists) {
            if (!area->box().contains(x, y)) continue;
            const int index = (y - area->box().y + area->offset()) / kRowH;
            if (index >= 0 && index < static_cast<int>(rows->size()))
                select((*rows)[static_cast<std::size_t>(index)].id);
        }
        return true;
    }

    if (e.type == SDL_MOUSEBUTTONUP && e.button.button == SDL_BUTTON_LEFT) {
        const Button was = std::exchange(pressed_, Button::None);
        if (was == Button::None) return false;
        const Rect& box = was == Button::Purchase ? buy_rect_ : license_rect_;
        if (!box.contains(e.button.x, e.button.y)) return true;
        audio_->button_up();
        // The callback changes the lists, so the id is copied first.
        const std::string id = selected_id_;
        const auto& callback = was == Button::Purchase ? on_purchase : on_license;
        if (callback) callback(id);
        return true;
    }
    return false;
}

std::string AdvancesPanel::hint(int x, int y) const {
    const auto text = [&](const std::string& key) { return registry_->text(key, ""); };
    const int left = bounds_.x, top = bounds_.y, low = bounds_.y + extra_h_;

    // A button and its label are only there when it would do something.
    const AdvanceRow* row = selected();
    if (row && row->can_buy &&
        (buy_rect_.contains(x, y) || shifted(kBuyLabel, left, top).contains(x, y)))
        return text("prog.hint.buyb");
    if (row && row->can_license &&
        (license_rect_.contains(x, y) || shifted(kLicenseLabel, left, low).contains(x, y)))
        return text("prog.hint.licb");
    if (shifted(kSaleHead, left, top).contains(x, y)) return text("prog.hint.buyl");
    if (shifted(kOwnedHead, left, top).contains(x, y)) return text("prog.hint.ownl");

    const std::pair<const ScrollArea*, const std::vector<AdvanceRow>*> lists[] = {
        {&sale_area_, &for_sale_}, {&owned_area_, &owned_}};
    for (const auto& [area, rows] : lists) {
        const Rect& box = area->box();
        if (!box.contains(x, y) || x >= box.x + kRowW) continue;
        const int index = (y - box.y + area->offset()) / kRowH;
        if (index >= 0 && index < static_cast<int>(rows->size()))
            return text((*rows)[static_cast<std::size_t>(index)].hint);
    }
    return "";
}

void AdvancesPanel::update(float dt) {
    sale_area_.update(dt, *audio_);
    owned_area_.update(dt, *audio_);
    text_area_.update(dt, *audio_);
}

void AdvancesPanel::render_list(SDL_Renderer* renderer, FontCache& fonts,
                                const ScrollArea& area,
                                const std::vector<AdvanceRow>& rows) const {
    render::BitmapFont* font = fonts.get("sans", 9);
    const SDL_Rect clip = area.box().to_sdl();
    SDL_RenderSetClipRect(renderer, &clip);
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const int y = area.box().y + static_cast<int>(i) * kRowH - area.offset();
        if (y + kRowH <= area.box().y || y >= area.box().y + area.box().h) continue;
        if (rows[i].id == selected_id_)
            blit_frame(renderer, *sprites_, "ui.a_ui.stdc.sele", 0,
                       {area.box().x, y, kRowW, kRowH});
        if (const data::SpriteEntry* icon = sprites_->entry(rows[i].icon))
            blit(renderer, *sprites_, icon->id, area.box().x, y + (kRowH - icon->height) / 2);
        draw_line(renderer, font, rows[i].text, {area.box().x + 16, y, 178, kRowH}, kWhite,
                  false, 1);
    }
    SDL_RenderSetClipRect(renderer, nullptr);
    area.render_bar(renderer, *sprites_);
}

void AdvancesPanel::render(SDL_Renderer* renderer, FontCache& fonts) const {
    if (const render::Texture* back = sprites_->get("ui.a_ui.tech.back"))
        draw_heightened(renderer, back->handle(), kW, kH, bounds_.x, bounds_.y, bounds_.h,
                        kStretch);

    const int x = bounds_.x, y = bounds_.y, low = bounds_.y + extra_h_;
    const auto text = [&](const char* key, const char* face, int size, const Rect& box,
                          SDL_Color colour, bool centre) {
        draw_line(renderer, fonts.get(face, size), registry_->text(key, key), box, colour,
                  centre, 1);
    };
    text("prog.labl.titl", "seri", 11, shifted(kTitle, x, y), kGold, true);
    text("prog.labl.buyl", "seri", 10, shifted(kSaleHead, x, y), kTan, true);
    text("prog.labl.ownl", "seri", 10, shifted(kOwnedHead, x, y), kTan, true);

    render_list(renderer, fonts, sale_area_, for_sale_);
    render_list(renderer, fonts, owned_area_, owned_);

    // A button that would do nothing is not shown.
    const AdvanceRow* row = selected();
    if (row && row->can_buy) {
        blit_frame(renderer, *sprites_, "ui.a_ui.stdc.mbut", pressed_ == Button::Purchase,
                   buy_rect_);
        text("prog.labl.buyb", "seri", 10, shifted(kBuyLabel, x, y), kTan, false);
    }
    if (row && row->can_license) {
        blit_frame(renderer, *sprites_, "ui.a_ui.stdc.mbut", pressed_ == Button::License,
                   license_rect_);
        text("prog.labl.licb", "seri", 10, shifted(kLicenseLabel, x, low), kTan, false);
    }
    if (!row) return;

    draw_line(renderer, fonts.get("seri", 10), detail_.name, shifted(kName, x, low), kWhite,
              true, 1);
    render::BitmapFont* font = fonts.get("sans", 9);
    if (!font) return;
    const Rect box = shifted(kText, x, low);
    const std::vector<std::string> lines = wrap_text(*font, detail_.text, kTextWidth);
    const int line_h = cell_height(*font);
    text_area_.set(box, static_cast<int>(lines.size()) * line_h, line_h);
    const SDL_Rect clip = box.to_sdl();
    SDL_RenderSetClipRect(renderer, &clip);
    int line_y = box.y - text_area_.offset();
    for (const std::string& line : lines) {
        draw_line(renderer, font, line, {box.x, line_y, box.w, line_h}, kWhite, false, 1);
        line_y += line_h;
    }
    SDL_RenderSetClipRect(renderer, nullptr);
    text_area_.render_bar(renderer, *sprites_);
}

}  // namespace opente::ui
