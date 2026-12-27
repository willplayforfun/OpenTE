#include "gameplay/resource_window.h"

#include <algorithm>

#include "gameplay/commodity_hint.h"
#include "render/font_cache.h"
#include "ui/text_layout.h"

namespace opente::gameplay {

namespace {

constexpr int kWidth = 256;
constexpr int kHeight = 165;
constexpr int kFillW = 189;

constexpr SDL_Color kWhite = {255, 255, 255, 255};
constexpr SDL_Color kGold = {252, 193, 66, 255};
constexpr SDL_Color kShadow = {63, 56, 48, 255};

/// One line of text centred up and down in `box`, over a shadow one pixel below.
void draw_text(SDL_Renderer* renderer, const render::BitmapFont* font,
               const std::string& text, const ui::Rect& box, SDL_Color color,
               bool centre = false) {
    if (!font || text.empty()) return;
    const int x = centre ? box.x + (box.w - font->measure_text(text.c_str())) / 2 : box.x;
    const int baseline = box.y + (box.h - ui::cell_height(*font)) / 2 + font->ascender();
    font->draw_text(renderer, text.c_str(), x, baseline + 1, kShadow);
    font->draw_text(renderer, text.c_str(), x, baseline, color);
}

/// The first `w` pixels of a sprite (all of it if `w` is 0), at its own size.
void blit(SDL_Renderer* renderer, render::SpriteCache& sprites, const std::string& id, int x,
          int y, int w = 0) {
    const render::Texture* texture = sprites.get(id);
    if (!texture) return;
    const SDL_Rect src{0, 0, w > 0 ? std::min(w, texture->width()) : texture->width(),
                       texture->height()};
    const SDL_Rect dst{x, y, src.w, src.h};
    SDL_RenderCopy(renderer, texture->handle(), &src, &dst);
}

}  // namespace

ResourceWindow::ResourceWindow(const data::DataRegistry& registry, sim::GameSession& session,
                               render::SpriteCache& sprites, audio::AudioSystem& audio,
                               int region, int x, int y, SDL_Point anchor)
    : registry_(&registry),
      session_(&session),
      sprites_(&sprites),
      audio_(&audio),
      region_(region),
      x_(x),
      y_(y),
      position_{anchor.x - kWidth / 2, anchor.y - kHeight / 2} {}

const world::PlacedBuilding* ResourceWindow::building() const {
    for (const world::PlacedBuilding& b : session_->world().region(region_).buildings())
        if (b.x == x_ && b.y == y_) return &b;
    return nullptr;
}

std::string ResourceWindow::commodity() const {
    const world::PlacedBuilding* shown = building();
    if (!shown) return "";
    const std::string tag = shown->id.substr(shown->id.find('.') + 1);
    for (const auto& [id, entry] : registry_->episode(session_->episode_id()).commodities)
        if (entry.produced_by_building == tag) return id;
    return "";
}

void ResourceWindow::layout(ui::Rect canvas) {
    canvas_ = canvas;
    position_.x = std::clamp(position_.x, 0, std::max(0, canvas.w - kWidth));
    position_.y = std::clamp(position_.y, 0, std::max(0, canvas.h - kHeight));
    bounds_ = {position_.x, position_.y, kWidth, kHeight};
}

ui::Rect ResourceWindow::at(int x, int y, int w, int h) const {
    return {bounds_.x + x, bounds_.y + y, w, h};
}

void ResourceWindow::render(SDL_Renderer* renderer, ui::FontCache& fonts) const {
    const world::PlacedBuilding* shown = building();
    if (!shown) return;
    blit(renderer, *sprites_, "ui.a_ui.reso.back", bounds_.x, bounds_.y);
    draw_text(renderer, fonts.get("seri", 11), registry_->building(shown->id).name,
              at(32, 13, 193, 20), kGold, true);
    if (const render::Texture* quit = sprites_->get("ui.a_ui.stdc.quit")) {
        const SDL_Rect src{closing_ ? 28 : 0, 0, 28, 27};
        const SDL_Rect dst = at(225, 12, 28, 27).to_sdl();
        SDL_RenderCopy(renderer, quit->handle(), &src, &dst);
    }

    const sim::Member* member = session_->economy().member_at(region_, x_, y_);
    const sim::Line* line = member && !member->lines.empty() ? &member->lines.front() : nullptr;
    draw_text(renderer, fonts.get("sans", 11),
              registry_->text(line && line->on ? "reso.labl.acti" : "reso.labl.inac"),
              at(38, 58, 195, 20), kWhite);

    const std::string good = commodity();
    if (!good.empty()) {
        const std::string icon = "ui.d_ui.comm." + good;
        blit(renderer, *sprites_, sprites_->entry(icon) ? icon : "ui.d_ui.comm._unk",
             bounds_.x + 38, bounds_.y + 85);
        draw_text(renderer, fonts.get("sans", 10), registry_->commodity(good).name,
                  at(70, 87, 163, 20), kGold);
    }

    // How much of the unit in hand is done.
    blit(renderer, *sprites_, "ui.a_ui.comm.item.demb", bounds_.x + 33, bounds_.y + 122);
    if (line && line->duration > 0) {
        const int done = kFillW * (line->duration - line->countdown) / line->duration;
        if (done > 0)
            blit(renderer, *sprites_, "ui.a_ui.comm.item.demf", bounds_.x + 34,
                 bounds_.y + 123, done);
    }
}

std::string ResourceWindow::hint(int x, int y) const {
    const world::PlacedBuilding* shown = building();
    if (!shown || !bounds_.contains(x, y)) return "";
    if (at(33, 122, 191, 10).contains(x, y)) return registry_->text("reso.hint.fram");
    const std::string good = commodity();
    if (good.empty() || !at(38, 85, 195, 23).contains(x, y)) return "";
    return commodity_hint(*registry_, registry_->episode(session_->episode_id()),
                          session_->world().region(region_).culture_set(), good);
}

bool ResourceWindow::handle_event(const SDL_Event& e) {
    const auto on_close = [&](int x, int y) { return at(225, 12, 28, 27).contains(x, y); };
    switch (e.type) {
        case SDL_MOUSEWHEEL:
            return bounds_.contains(e.wheel.mouseX, e.wheel.mouseY);
        case SDL_MOUSEBUTTONDOWN:
            if (!bounds_.contains(e.button.x, e.button.y)) return false;
            if (e.button.button == SDL_BUTTON_LEFT) {
                closing_ = on_close(e.button.x, e.button.y);
                if (closing_) audio_->button_down();
                // Anywhere else picks the window up.
                dragging_ = !closing_;
                grab_ = {e.button.x - bounds_.x, e.button.y - bounds_.y};
            }
            return true;
        case SDL_MOUSEMOTION:
            if (!dragging_) return false;
            position_ = {e.motion.x - grab_.x, e.motion.y - grab_.y};
            layout(canvas_);
            return true;
        case SDL_MOUSEBUTTONUP:
            if (e.button.button == SDL_BUTTON_LEFT && dragging_) {
                dragging_ = false;
                return true;
            }
            if (e.button.button == SDL_BUTTON_LEFT && closing_) {
                closing_ = false;
                if (on_close(e.button.x, e.button.y)) {
                    audio_->button_up();
                    close_requested_ = true;
                }
                return true;
            }
            return bounds_.contains(e.button.x, e.button.y);
        default:
            return false;
    }
}

}  // namespace opente::gameplay
