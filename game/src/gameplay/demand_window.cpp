#include "gameplay/demand_window.h"

#include <algorithm>

#include "gameplay/commodity_hint.h"
#include "render/font_cache.h"
#include "ui/text_layout.h"

namespace opente::gameplay {

namespace {

constexpr int kWidth = 256;
// The taller window has room for the text under the list.
constexpr int kShortHeight = 238;
constexpr int kTallHeight = 294;
constexpr int kListX = 15, kListY = 71, kListW = 230, kListH = 150;
constexpr int kRowH = 30;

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

void blit(SDL_Renderer* renderer, render::SpriteCache& sprites, const std::string& id, int x,
          int y) {
    const render::Texture* texture = sprites.get(id);
    if (!texture) return;
    const SDL_Rect dst{x, y, texture->width(), texture->height()};
    SDL_RenderCopy(renderer, texture->handle(), nullptr, &dst);
}

/// A building id without its culture.
std::string tag_of(const std::string& id) { return id.substr(id.find('.') + 1); }

}  // namespace

DemandWindow::DemandWindow(const data::DataRegistry& registry, sim::GameSession& session,
                           render::SpriteCache& sprites, audio::AudioSystem& audio,
                           int region, int x, int y, SDL_Point anchor)
    : registry_(&registry),
      session_(&session),
      sprites_(&sprites),
      audio_(&audio),
      region_(region),
      x_(x),
      y_(y),
      position_{anchor.x - kWidth / 2, anchor.y - kShortHeight / 2} {}

const world::PlacedBuilding* DemandWindow::building() const {
    for (const world::PlacedBuilding& b : session_->world().region(region_).buildings())
        if (b.x == x_ && b.y == y_) return &b;
    return nullptr;
}

std::vector<sim::DemandRow> DemandWindow::rows() const {
    const world::PlacedBuilding* shown = building();
    return shown ? session_->demand_rows(region_, *shown) : std::vector<sim::DemandRow>{};
}

std::string DemandWindow::footer() const {
    const world::PlacedBuilding* shown = building();
    if (!shown) return "";
    const std::string tag = tag_of(shown->id);
    if (tag == "dwel") return registry_->text("dmnd.labl.dtip");

    const std::vector<std::string> guards = session_->allowed_guards(tag);
    if (guards.empty()) return "";
    std::string text = registry_->text(guards.size() == 1 ? "dmnd.labl.guar"
                                                          : "dmnd.labl.guas");
    for (std::size_t i = 0; i < guards.size(); ++i) {
        if (i > 0) text += ", ";
        text += registry_->guard(guards[i]).combat.name;
    }
    return text;
}

void DemandWindow::layout(ui::Rect canvas) {
    canvas_ = canvas;
    const int height = footer().empty() ? kShortHeight : kTallHeight;
    position_.x = std::clamp(position_.x, 0, std::max(0, canvas.w - kWidth));
    position_.y = std::clamp(position_.y, 0, std::max(0, canvas.h - height));
    bounds_ = {position_.x, position_.y, kWidth, height};
    list_.set(at(kListX, kListY, kListW, kListH),
              static_cast<int>(rows().size()) * kRowH, kRowH);
}

void DemandWindow::update(float dt) {
    layout(canvas_);  // what it lists follows the advances
    list_.update(dt);
}

ui::Rect DemandWindow::at(int x, int y, int w, int h) const {
    return {bounds_.x + x, bounds_.y + y, w, h};
}

void DemandWindow::render(SDL_Renderer* renderer, ui::FontCache& fonts) const {
    const world::PlacedBuilding* shown = building();
    if (!shown) return;
    const std::string under = footer();
    blit(renderer, *sprites_, under.empty() ? "ui.a_ui.dmnd.sbac" : "ui.a_ui.dmnd.bbac",
         bounds_.x, bounds_.y);
    draw_text(renderer, fonts.get("seri", 11), registry_->building(shown->id).name,
              at(32, 13, 193, 20), kGold, true);
    if (const render::Texture* quit = sprites_->get("ui.a_ui.stdc.quit")) {
        const SDL_Rect src{closing_ ? 28 : 0, 0, 28, 27};
        const SDL_Rect dst = at(225, 12, 28, 27).to_sdl();
        SDL_RenderCopy(renderer, quit->handle(), &src, &dst);
    }
    draw_text(renderer, fonts.get("sans", 10), registry_->text("dmnd.labl.dema"),
              at(14, 47, 209, 20), kWhite);

    const SDL_Rect clip = list_.box().to_sdl();
    SDL_RenderSetClipRect(renderer, &clip);
    int y = list_.box().y - list_.offset();
    for (const sim::DemandRow& row : rows()) {
        if (y + kRowH > clip.y && y < clip.y + clip.h) {
            const int x = list_.box().x;
            const std::string icon = "ui.d_ui.comm." + row.commodity;
            blit(renderer, *sprites_, sprites_->entry(icon) ? icon : "ui.d_ui.comm._unk",
                 x + 3, y + 3);
            // The level's picture stands on the bottom of its box.
            const std::string level = "ui.a_ui.dmnd.lev" + std::to_string(row.level);
            if (const render::Texture* picture = sprites_->get(level))
                blit(renderer, *sprites_, level, x + 28, y + 2 + 26 - picture->height());
            draw_text(renderer, fonts.get("sans", 10),
                      registry_->commodity(row.commodity).name,
                      {x + 60, y + 6, 145, 20}, kGold);
        }
        y += kRowH;
    }
    SDL_RenderSetClipRect(renderer, nullptr);
    if (const render::Texture* bar = sprites_->get("ui.a_ui.stdc.vscr"))
        list_.render_bar(renderer, bar->handle());

    if (under.empty()) return;
    if (render::BitmapFont* font = fonts.get("sans", 9))
        ui::draw_paragraph(renderer, font, under, at(14, 225, 230, 62), kWhite, 1);
}

std::string DemandWindow::hint(int x, int y) const {
    const world::PlacedBuilding* shown = building();
    if (!shown || !list_.box().contains(x, y)) return "";
    const std::vector<sim::DemandRow> listed = rows();
    const int down = y - list_.box().y + list_.offset();
    const std::size_t index = static_cast<std::size_t>(down / kRowH);
    // Only the good's icon has one.
    const int in_x = x - list_.box().x, in_y = down % kRowH;
    if (index >= listed.size() || in_x < 3 || in_x >= 26 || in_y < 3 || in_y >= 26) return "";
    return commodity_hint(*registry_, registry_->episode(session_->episode_id()),
                          session_->world().region(region_).culture_set(),
                          listed[index].commodity);
}

bool DemandWindow::handle_event(const SDL_Event& e) {
    const auto on_close = [&](int x, int y) { return at(225, 12, 28, 27).contains(x, y); };
    switch (e.type) {
        case SDL_MOUSEWHEEL:
            if (!bounds_.contains(e.wheel.mouseX, e.wheel.mouseY)) return false;
            list_.handle_event(e, *audio_);
            return true;
        case SDL_MOUSEBUTTONDOWN:
            if (!bounds_.contains(e.button.x, e.button.y)) return false;
            if (e.button.button != SDL_BUTTON_LEFT) return true;
            if (list_.handle_event(e, *audio_)) {
                scrolling_ = true;
                return true;
            }
            closing_ = on_close(e.button.x, e.button.y);
            if (closing_) {
                audio_->button_down();
            } else if (!list_.box().contains(e.button.x, e.button.y)) {
                // Anywhere else picks the window up.
                dragging_ = true;
                grab_ = {e.button.x - bounds_.x, e.button.y - bounds_.y};
            }
            return true;
        case SDL_MOUSEMOTION:
            if (scrolling_) return list_.handle_event(e, *audio_);
            if (!dragging_) {
                list_.handle_event(e, *audio_);  // it keeps track of the pointer
                return false;
            }
            position_ = {e.motion.x - grab_.x, e.motion.y - grab_.y};
            layout(canvas_);
            return true;
        case SDL_MOUSEBUTTONUP:
            if (e.button.button != SDL_BUTTON_LEFT)
                return bounds_.contains(e.button.x, e.button.y);
            if (scrolling_) {
                scrolling_ = false;
                list_.handle_event(e, *audio_);
                return true;
            }
            if (dragging_) {
                dragging_ = false;
                return true;
            }
            if (closing_) {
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
