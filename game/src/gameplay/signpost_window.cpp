#include "gameplay/signpost_window.h"

#include <utility>
#include <vector>

#include "ui/palette.h"
#include "ui/sprite_draw.h"
#include "ui/text_layout.h"

namespace opente::gameplay {

namespace {

using ui::kGold;
using ui::kWhite;

constexpr SDL_Point kSize = {266, 188};

constexpr SDL_Color kDarkShadow = {63, 56, 48, 255};
constexpr SDL_Color kGreyShadow = {128, 128, 128, 255};

void draw_centered(SDL_Renderer* renderer, render::BitmapFont* font,
                   const std::string& text, const ui::Rect& box, SDL_Color color,
                   SDL_Color shadow) {
    if (!font || text.empty()) return;
    const int x = box.x + (box.w - font->measure_rich_text(text.c_str())) / 2;
    const int baseline = box.y + (box.h - ui::cell_height(*font)) / 2 + font->ascender();
    font->draw_rich_text_shadowed(renderer, text.c_str(), x, baseline, color, shadow, 1, 1);
}

}  // namespace

SignpostWindow::SignpostWindow(const Context& context, const Place& place, SDL_Point anchor,
                               Content content)
    : MapWindow(context, place, anchor, kSize), content_(std::move(content)) {}

std::optional<SignpostWindow::Content> SignpostWindow::describe(
    const Context& context, int region, const world::SpecialPoint& sign) {
    const data::DataRegistry& registry = context.registry;
    const world::World& world = context.session.world();
    const world::Region& here = world.region(region);
    const auto episode = registry.episodes().find(here.episode());
    if (episode == registry.episodes().end()) return std::nullopt;
    const auto entry = episode->second.signs.find(sign.id);
    if (entry == episode->second.signs.end()) return std::nullopt;
    const auto mate = world.find_signpost(entry->second.mate);
    if (!mate) return std::nullopt;
    const std::string& destination = world.region(mate->region).name();
    const auto type = registry.buildings().find(here.culture_set() + "." + sign.kind);

    Content content;
    content.id = sign.id;
    content.title = entry->second.name;
    content.desc = registry.text("sign.labl.desc");
    ui::replace_token(content.desc, "[1:signpost type]",
                      type != registry.buildings().end() ? type->second.name : "");
    ui::replace_token(content.desc, "[2:region name]", here.name());
    ui::replace_token(content.desc, "[3:region name]", destination);
    if (context.session.bandits_about()) {
        const sim::BanditOutlook outlook = context.session.bandit_outlook(region, sign.id);
        const std::string words = "comb.qual.";
        content.combat = registry.text("sign.labl.peri", "Bandit Presence: ") +
                         registry.text(words + outlook.presence);
        content.force = registry.text("sign.labl.forc", "Bandit Force: ") +
                        registry.text(words + outlook.force);
    } else {
        content.combat = registry.text("sign.labl.disa", "(Combat disabled)");
    }
    content.button = registry.text("sign.labl.swit");
    ui::replace_token(content.button, "[1:region name]", destination);
    content.mate = {mate->region, static_cast<int>(mate->point->x),
                    static_cast<int>(mate->point->y)};
    return content;
}

SDL_Point SignpostWindow::size() const { return kSize; }

std::vector<const sim::ActiveEvent*> SignpostWindow::shown_events() const {
    return session_->events().on_signpost(place().region, content_.id);
}

MapWindow::Button SignpostWindow::button_at(int x, int y) const {
    return switch_box().contains(x, y) ? Button{kSwitch, ""} : Button{};
}

void SignpostWindow::click(const Button&) {
    close_requested_ = true;
    if (on_travel) on_travel(content_.mate.region, content_.mate.x, content_.mate.y);
}

void SignpostWindow::render(SDL_Renderer* renderer, ui::FontCache& fonts) const {
    ui::blit_frame(renderer, *sprites_, "ui.a_ui.sign.back", 0, bounds_);
    draw_centered(renderer, fonts.get("seri", 11), content_.title, at(28, 13, 200, 20),
                  kGold, kDarkShadow);
    draw_close_button(renderer);
    draw_event_icons(renderer);

    if (render::BitmapFont* font = fonts.get("sans", 9)) {
        const ui::Rect box = at(7, 45, 249, 44);
        ui::stack_lines(*font, ui::wrap_text(*font, content_.desc, box.w), box, true,
                        [&](const std::string& line, const ui::Rect& r) {
                            draw_centered(renderer, font, line, r, kWhite, kDarkShadow);
                        });
        draw_centered(renderer, font, content_.combat, at(17, 96, 221, 19), kGold,
                      kDarkShadow);
        draw_centered(renderer, font, content_.force, at(17, 118, 221, 19), kGold,
                      kDarkShadow);
    }

    const bool down = held(kSwitch);
    ui::blit_frame(renderer, *sprites_, "ui.a_ui.sign.butt", down, switch_box());
    draw_centered(renderer, fonts.get("sans", 10), content_.button,
                  ui::shifted(switch_box(), 0, down), kWhite, kGreyShadow);
}

}  // namespace opente::gameplay
