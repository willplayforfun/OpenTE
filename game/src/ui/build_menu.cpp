#include "ui/build_menu.h"

#include <algorithm>
#include <cctype>
#include <string>
#include <utility>

#include "render/font.h"
#include "render/font_cache.h"
#include "ui/number_format.h"
#include "ui/palette.h"
#include "ui/text_layout.h"

namespace opente::ui {

namespace {

inline void sdl_fill(SDL_Renderer* r, const Rect& rect,
                     Uint8 red, Uint8 g, Uint8 b, Uint8 a) {
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(r, red, g, b, a);
    SDL_Rect sr = rect.to_sdl();
    SDL_RenderFillRect(r, &sr);
}

inline void sdl_outline(SDL_Renderer* r, const Rect& rect,
                        Uint8 red, Uint8 g, Uint8 b, Uint8 a) {
    SDL_SetRenderDrawColor(r, red, g, b, a);
    SDL_Rect sr = rect.to_sdl();
    SDL_RenderDrawRect(r, &sr);
}

// All text in the menu has a 1px drop shadow.
constexpr SDL_Color kTextShadow{0, 0, 0, 255};

void draw_centred(SDL_Renderer* r, Font* f, const Rect& rect,
                  const char* text, SDL_Color c) {
    if (!f || !text || !text[0]) return;
    const int tw = f->measure_text(text);
    const int th = f->ascender() + f->descender();
    const int x  = rect.x + (rect.w - tw) / 2;
    const int y  = rect.y + (rect.h - th) / 2 + f->ascender();
    f->draw_text_shadowed(r, text, x, y, c, kTextShadow);
}

void draw_left(SDL_Renderer* r, Font* f,
               int x, int row_y, int row_h,
               const char* text, SDL_Color c) {
    if (!f || !text || !text[0]) return;
    const int y = row_y + (row_h - (f->ascender() + f->descender())) / 2 + f->ascender();
    f->draw_text_shadowed(r, text, x, y, c, kTextShadow);
}

void draw_right(SDL_Renderer* r, Font* f,
                int rect_x, int rect_w, int row_y, int row_h,
                const char* text, SDL_Color c) {
    if (!f || !text || !text[0]) return;
    const int tw = f->measure_text(text);
    const int x  = rect_x + rect_w - tw - 4;
    const int y  = row_y + (row_h - (f->ascender() + f->descender())) / 2 + f->ascender();
    f->draw_text_shadowed(r, text, x, y, c, kTextShadow);
}

// Substitutes positional placeholder tokens "[N word…]" in a `text.{}` template
// with args[N-1] (1-based index), e.g. "CONFIRM ([1 cost] coins)" + {"50"} ->
// "CONFIRM (50 coins)". A token whose index has no matching arg is dropped.
// Non-token text (and any '[' that isn't a "[<digits> …]" token) is copied
// verbatim.
std::string substitute(const std::string& tmpl,
                       const std::vector<std::string>& args) {
    std::string out;
    out.reserve(tmpl.size());
    for (std::size_t i = 0; i < tmpl.size(); ++i) {
        if (tmpl[i] == '[') {
            const std::size_t close = tmpl.find(']', i);
            if (close != std::string::npos) {
                std::size_t j = i + 1;
                int idx = 0;
                bool have = false;
                while (j < close && std::isdigit(static_cast<unsigned char>(tmpl[j]))) {
                    idx = idx * 10 + (tmpl[j] - '0');
                    have = true;
                    ++j;
                }
                if (have) {  // a real "[N …]" token — replace the whole bracket
                    if (idx >= 1 && idx <= static_cast<int>(args.size()))
                        out += args[idx - 1];
                    i = close;  // skip to ']'
                    continue;
                }
            }
        }
        out += tmpl[i];
    }
    return out;
}

}  // namespace

// ---------------------------------------------------------------------------

void BuildMenu::blit_skin(SDL_Renderer* r, const SkinSprite& s, int ox, int oy,
                          int frame, int nframes) {
    if (!s.valid()) return;
    if (nframes < 1) nframes = 1;
    const int fw = s.w / nframes;
    const SDL_Rect src{frame * fw, 0, fw, s.h};
    const SDL_Rect dst{ox + s.anchor_x, oy + s.anchor_y, fw, s.h};
    SDL_RenderCopy(r, s.tex, &src, &dst);
}

// ---------------------------------------------------------------------------
// Constructor / data setters
// ---------------------------------------------------------------------------

BuildMenu::BuildMenu(render::SpriteCache& sprites, audio::AudioSystem& audio, ConsSkin skin)
    : sprites_(&sprites), audio_(&audio), skin_(std::move(skin)) {}

void BuildMenu::set_data(const BuildMenuData& data) {
    for (int t = 0; t < kNumTabs; ++t)
        tab_entries_[t] = data.tabs[t];
    // The selection stays on the same entry, whose row may have moved.
    selected_row_ = -1;
    const auto& entries = active_entries();
    for (int i = 0; i < static_cast<int>(entries.size()); ++i)
        if (entries[static_cast<std::size_t>(i)].id == selected_id_) selected_row_ = i;
    if (selected_row_ < 0) selected_id_.clear();
    hover_row_ = -1;
    place_list();
}

void BuildMenu::set_strings(BuildMenuStrings strings) {
    text_ = std::move(strings);
}

void BuildMenu::set_path_sprites(std::map<std::string, SkinSprite> sprites) {
    path_sprites_ = std::move(sprites);
}

void BuildMenu::set_confirm_visible(bool visible) {
    confirm_visible_ = visible;
}

void BuildMenu::set_construction_mode_active(bool active) {
    construction_mode_active_ = active;
}

void BuildMenu::clear_selection() {
    selected_id_.clear();
    selected_row_ = -1;
}

// ---------------------------------------------------------------------------
// layout
// ---------------------------------------------------------------------------

void BuildMenu::layout(Rect window_bounds) {
    const int panel_w = skin_.valid() ? skin_.background.w  : kFallbackWidth;
    extra_h_ = std::max(0, window_bounds.h - kBaseH);
    const int panel_h = (skin_.valid() ? skin_.background.h : kFallbackHeight) + extra_h_;

    // Flush below the top bar (HudBars::kTopBarH), at the left edge.
    static constexpr int kHudTopH = 20;
    menu_rect_ = {0, kHudTopH, panel_w, panel_h};
    bounds_    = menu_rect_;

    if (skin_.valid()) {
        dialog_ox_ = menu_rect_.x - skin_.background.anchor_x;
        dialog_oy_ = menu_rect_.y - skin_.background.anchor_y;
    }

    const int mx = menu_rect_.x, my = menu_rect_.y;

    // Five category rows (thin 20px text rows), order = kTabs.
    for (int i = 0; i < kNumTabs; ++i) {
        tab_rects_[i] = {mx + kCatX, my + kCatY[i], kCatW, kCatH};
    }

    const int below = my + extra_h_;  // origin for what sits under the list
    preview_rect_ = {mx + kPrevX, below + kPrevY, kPrevW, kPrevH};
    info_rect_    = {mx + kDescX, below + kDescY, kDescW, kDescH};
    conf_rect_    = {mx + kBtnX,  below + kConfY, kBtnW, kBtnH};
    canc_rect_    = {mx + kBtnX,  below + kCancY, kBtnW, kBtnH};

    if (!skin_.valid()) {
        bg_panel_ = std::make_unique<Panel>(SDL_Color{20, 22, 35, 235});
        bg_panel_->layout(menu_rect_);
    }

    // Also runs on a window resize, so the selection is kept.
    place_list();
}

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

const BuildMenuEntry* BuildMenu::selected_entry() const noexcept {
    if (selected_row_ < 0) return nullptr;
    const auto& e = active_entries();
    if (selected_row_ >= static_cast<int>(e.size())) return nullptr;
    return &e[selected_row_];
}

void BuildMenu::place_list() {
    list_.set({menu_rect_.x + kListX, menu_rect_.y + kListY, kListW, kListH + extra_h_},
              static_cast<int>(active_entries().size()) * kRowHeight, kRowHeight);
}

int BuildMenu::row_at(int y) const noexcept {
    return (y - list_.box().y + list_.offset()) / kRowHeight;
}

void BuildMenu::switch_tab(int tab) {
    active_tab_   = tab;
    selected_id_.clear();
    selected_row_ = -1;
    hover_row_    = -1;
    list_.reset();
    place_list();
}

// ---------------------------------------------------------------------------
// Rendering helpers
// ---------------------------------------------------------------------------

void BuildMenu::render_list(SDL_Renderer* r, Font* font) const {
    const Rect& box = list_.box();
    const SDL_Rect clip = box.to_sdl();
    SDL_RenderSetClipRect(r, &clip);

    const auto& entries = active_entries();  // std::vector<BuildMenuEntry>
    for (int i = 0; i < static_cast<int>(entries.size()); ++i) {
        const int sy = box.y + i * kRowHeight - list_.offset();
        if (sy + kRowHeight <= box.y) continue;
        if (sy >= box.y + box.h)      break;

        // The highlight is narrower than the list and flush with its left edge,
        // so it sits inside the panel's recessed groove.
        const bool has_row_sprite = skin_.valid() && skin_.row_selection.valid();
        const int row_w = has_row_sprite ? skin_.row_selection.w : kRowWidth;

        if (i == selected_row_) {
            if (has_row_sprite) {
                const int vy = sy + (kRowHeight - skin_.row_selection.h) / 2;
                const SDL_Rect dst{box.x, vy,
                                   skin_.row_selection.w, skin_.row_selection.h};
                SDL_RenderCopy(r, skin_.row_selection.tex, nullptr, &dst);
            } else {
                sdl_fill(r, {box.x, sy, row_w, kRowHeight},
                         60, 80, 30, 200);
            }
        } else if (i == hover_row_) {
            sdl_fill(r, {box.x, sy, row_w, kRowHeight}, 50, 55, 30, 90);
        }

        const SDL_Color tc = kWhite;

        // Row label from cons.labl.bnam = "[1 building]   [2 cost] coins";
        // pathways (cost 0) just show the name.
        const std::string cs =
            entries[i].cost > 0
                ? substitute(text_.row, {entries[i].label,
                                         format_number(entries[i].cost)})
                : entries[i].label;
        draw_left(r, font, box.x + 6, sy, kRowHeight, cs.c_str(), tc);
    }

    SDL_RenderSetClipRect(r, nullptr);
    list_.render_bar(r, *sprites_);
}

void BuildMenu::render_preview(SDL_Renderer* r) const {
    const BuildMenuEntry* sel = selected_entry();

    if (sel && sel->is_pathway) {
        const auto it = path_sprites_.find(sel->id);
        if (it != path_sprites_.end() && it->second.valid()) {
            const SkinSprite& s = it->second;
            // Centre the 228x88 path preview sprite in the 272x116 preview rect.
            const SDL_Rect dst{
                preview_rect_.x + (preview_rect_.w - s.w) / 2,
                preview_rect_.y + (preview_rect_.h - s.h) / 2,
                s.w, s.h,
            };
            SDL_RenderCopy(r, s.tex, nullptr, &dst);
            return;
        }
    }

    // The recessed preview frame is part of the cons.back art; don't paint a
    // synthetic box over it. (Building sprite preview not yet wired.) Only the
    // fallback no-skin path gets a placeholder box.
    if (!skin_.valid()) {
        sdl_fill(r, preview_rect_, 20, 20, 25, 180);
        sdl_outline(r, preview_rect_, 60, 58, 45, 140);
    }
}

void BuildMenu::render_info(SDL_Renderer* r, Font* name_font, Font* body_font) const {

    const BuildMenuEntry* sel = selected_entry();
    if (!sel || !name_font || !body_font) return;

    const int mx = menu_rect_.x, my = menu_rect_.y;

    // The name sits above the text box, with an engraved groove between them.
    const Rect title_rc{mx + kDLblX, my + extra_h_ + kDLblY, kDLblW, kDLblH};
    draw_centred(r, name_font, title_rc, sel->label.c_str(), kWhite);

    // Cost and wrapped description, centred.
    const int step    = body_font->ascender() + body_font->descender() + 3;
    const int box_cx  = info_rect_.x + kDescContentW / 2;
    const int bottom  = info_rect_.y + info_rect_.h;
    int y = info_rect_.y + 6 + body_font->ascender();

    auto draw_c = [&](const std::string& s, SDL_Color c) {
        if (s.empty() || y >= bottom) return;
        const int tw = body_font->measure_text(s.c_str());
        body_font->draw_text_shadowed(r, s.c_str(), box_cx - tw / 2, y, c, kTextShadow);
        y += step;
    };

    if (sel->cost > 0) {
        draw_c("Cost: " + format_number(sel->cost), kWhite);
        y += 2;
    }

    for (const std::string& line : wrap_text(*body_font, sel->desc, kDescContentW))
        draw_c(line, kWhite);
}

void BuildMenu::render_bottom_buttons(SDL_Renderer* r, Font* font) const {
    // Confirm — only shown when a building is pinned and ready to place.
    if (confirm_visible_) {
        if (skin_.valid() && skin_.confirm_btn.valid()) {
            blit_skin(r, skin_.confirm_btn, dialog_ox_, dialog_oy_ + extra_h_,
                      pressed_btn_ == Button::Confirm ? 1 : 0, 2);
        } else {
            sdl_fill(r, conf_rect_, 40, 80, 40, 220);
        }
        // cons.labl.conf = "CONFIRM     ([1 cost] coins)" — [1 cost] filled with
        // the selected building's cost.
        const BuildMenuEntry* sel = selected_entry();
        const int cost = path_price_ ? *path_price_
                       : (sel && sel->cost > 0) ? sel->cost : 0;
        const std::string label = substitute(text_.confirm, {format_number(cost)});
        draw_left(r, font, conf_rect_.x + 46, conf_rect_.y, conf_rect_.h,
                  label.c_str(), kTan);
    }

    // Cancel / exit — only shown once construction mode is active.
    if (construction_mode_active_) {
        if (skin_.valid() && skin_.cancel_btn.valid()) {
            blit_skin(r, skin_.cancel_btn, dialog_ox_, dialog_oy_ + extra_h_,
                      pressed_btn_ == Button::Exit ? 1 : 0, 2);
        } else {
            sdl_fill(r, canc_rect_, 55, 35, 35, 200);
        }
        // cons.labl.canc = "Exit construction mode" — mixed case, so seri
        // renders it as small caps (full E + small capitals).
        draw_left(r, font, canc_rect_.x + 46, canc_rect_.y, canc_rect_.h,
                  text_.cancel.c_str(), kTan);
    }
}

// ---------------------------------------------------------------------------
// render
// ---------------------------------------------------------------------------

void BuildMenu::render(SDL_Renderer* r, FontCache& fonts) const {
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);

    Font* f_title = fonts.get("seri", 11);
    Font* f_cat   = fonts.get("seri", 9);
    Font* f_list  = fonts.get("sans", 9);
    Font* f_name  = fonts.get("seri", 10);
    Font* f_body  = fonts.get("sans", 9);
    Font* f_btn   = fonts.get("seri", 10);
    // Fall back to the generic UI face if an atlas is missing, so text still
    // shows (degraded) rather than vanishing.
    if (!f_title) f_title = fonts.ui();
    if (!f_cat)   f_cat   = fonts.ui();
    if (!f_list)  f_list  = fonts.ui();
    if (!f_name)  f_name  = fonts.ui();
    if (!f_body)  f_body  = fonts.ui();
    if (!f_btn)   f_btn   = fonts.ui();

    // Background.
    if (skin_.valid()) {
        draw_heightened(r, skin_.background.tex, skin_.background.w, skin_.background.h,
                        menu_rect_.x, menu_rect_.y, menu_rect_.h, kStretchBand);
    } else {
        if (bg_panel_) bg_panel_->render(r, fonts);
        sdl_fill(r, {menu_rect_.x, menu_rect_.y, menu_rect_.w, kTitleH},
                 30, 34, 52, 255);
        draw_centred(r, f_title,
                        {menu_rect_.x, menu_rect_.y, menu_rect_.w, kTitleH},
                        text_.title.c_str(), kGold);
        SDL_SetRenderDrawColor(r, 80, 80, 120, 200);
        SDL_RenderDrawLine(r,
                           menu_rect_.x, menu_rect_.y + kTitleH,
                           menu_rect_.x + menu_rect_.w - 1, menu_rect_.y + kTitleH);
    }

    // Title text (drawn into the 'titl' rect when running with the skin; the
    // fallback path already drew its own header above).
    if (skin_.valid()) {
        const Rect title{menu_rect_.x + kTitleX, menu_rect_.y + kTitleY,
                         kTitleW, kTitleH};
        draw_centred(r, f_title, title, text_.title.c_str(), kGold);
    }

    // Five category rows — thin text rows; the active row gets the 'sele'
    // highlight bar (cons.sele is exactly 240x20 and aligns to this column).
    for (int i = 0; i < kNumTabs; ++i) {
        const Rect& tr  = tab_rects_[i];
        const bool  act = (i == active_tab_);

        if (act) {
            if (skin_.valid() && skin_.selection.valid()) {
                const int vy = tr.y + (tr.h - skin_.selection.h) / 2;
                const SDL_Rect dst{tr.x, vy,
                                   skin_.selection.w, skin_.selection.h};
                SDL_RenderCopy(r, skin_.selection.tex, nullptr, &dst);
            } else {
                sdl_fill(r, tr, 60, 80, 30, 200);
            }
        }

        // All rows are the same tan; only the bar marks the active one.
        draw_centred(r, f_cat, tr, text_.categories[i].c_str(), kTan);
    }

    render_list(r, f_list);
    render_preview(r);
    render_info(r, f_name, f_body);
    render_bottom_buttons(r, f_btn);
}

// ---------------------------------------------------------------------------
// handle_event
// ---------------------------------------------------------------------------

bool BuildMenu::handle_event(const SDL_Event& e) {
    // The scrollbar comes before the rows, which its column overlaps.
    if (list_.handle_event(e, *audio_)) return true;

    if (e.type == SDL_MOUSEMOTION) {
        const int mx = e.motion.x, my = e.motion.y;
        hover_row_ = -1;
        if (list_.box().contains(mx, my) &&
            row_at(my) < static_cast<int>(active_entries().size()))
            hover_row_ = row_at(my);
        return bounds_.contains(mx, my);
    }

    if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT) {
        const int mx = e.button.x, my = e.button.y;
        if (!bounds_.contains(mx, my)) return false;

        for (int i = 0; i < kNumTabs; ++i) {
            if (tab_rects_[i].contains(mx, my)) {
                pressed_tab_ = i;
                audio_->button_down();
                switch_tab(i);
                return true;
            }
        }

        if (list_.box().contains(mx, my)) {
            const int idx = row_at(my);
            const auto& entries = active_entries();
            if (idx < static_cast<int>(entries.size())) {
                pressed_row_ = idx;
                audio_->button_down();
                selected_row_ = idx;
                selected_id_  = entries[idx].id;
                if (on_item_selected) on_item_selected(selected_id_);
            }
            return true;
        }

        // Buttons: press on down (show the pressed frame), fire on release.
        if (confirm_visible_ && conf_rect_.contains(mx, my)) {
            pressed_btn_ = Button::Confirm;
            audio_->button_down();
            return true;
        }
        if (construction_mode_active_ && canc_rect_.contains(mx, my)) {
            pressed_btn_ = Button::Exit;
            audio_->button_down();
            return true;
        }

        return true;
    }

    if (e.type == SDL_MOUSEBUTTONUP && e.button.button == SDL_BUTTON_LEFT) {
        const int mx = e.button.x, my = e.button.y;
        const int tab = pressed_tab_, row = pressed_row_;
        pressed_tab_ = pressed_row_ = -1;
        if (tab >= 0) {
            if (tab_rects_[tab].contains(mx, my)) audio_->button_up();
            return true;
        }
        if (row >= 0) {
            if (list_.box().contains(mx, my) && row_at(my) == row) audio_->button_up();
            return true;
        }
        const Button was = std::exchange(pressed_btn_, Button::None);
        if (was == Button::Confirm && confirm_visible_ && conf_rect_.contains(mx, my)) {
            audio_->button_up();
            if (on_confirm_clicked) on_confirm_clicked();
            return true;
        }
        if (was == Button::Exit && construction_mode_active_ && canc_rect_.contains(mx, my)) {
            audio_->button_up();
            if (on_exit_clicked) on_exit_clicked();
            return true;
        }
        return was != Button::None;
    }

    return false;
}

}  // namespace opente::ui
