#include "gameplay/production_window.h"

#include <algorithm>
#include <utility>

#include "gameplay/commodity_hint.h"
#include "render/font_cache.h"
#include "ui/text_layout.h"

namespace opente::gameplay {

namespace {

constexpr int kWidth = 256;
constexpr int kTop = 101;     // the header's height
constexpr int kLineH = 40;
constexpr int kListX = 17;
constexpr int kBuyH = 42;     // the strip under an unowned workshop
constexpr int kOwnedH = 20;   // and under an owned one
constexpr int kArrowW = 83;
constexpr int kInputStep = 31;

constexpr SDL_Color kWhite = {255, 255, 255, 255};
constexpr SDL_Color kGold = {252, 193, 66, 255};
constexpr SDL_Color kShadow = {63, 56, 48, 255};
constexpr SDL_Color kWorking = {167, 218, 250, 255};
constexpr SDL_Color kIdle = {223, 92, 0, 255};

enum class Across { Left, Centre, Right };

/// One line of text centred up and down in `box`, over a shadow one pixel below.
void draw_text(SDL_Renderer* renderer, const render::BitmapFont* font,
               const std::string& text, const ui::Rect& box, SDL_Color color,
               Across across = Across::Left) {
    if (!font || text.empty()) return;
    const int width = font->measure_text(text.c_str());
    int x = box.x;
    if (across == Across::Centre) x += (box.w - width) / 2;
    else if (across == Across::Right) x += box.w - width;
    const int baseline = box.y + (box.h - ui::cell_height(*font)) / 2 + font->ascender();
    font->draw_text(renderer, text.c_str(), x, baseline + 1, kShadow);
    font->draw_text(renderer, text.c_str(), x, baseline, color);
}

/// Part of a sprite at its own size, its corner at `(x, y)`.
void blit(SDL_Renderer* renderer, render::SpriteCache& sprites, const std::string& id, int x,
          int y, SDL_Rect src = {0, 0, 0, 0}) {
    const render::Texture* texture = sprites.get(id);
    if (!texture) return;
    if (src.w == 0) src.w = texture->width();
    if (src.h == 0) src.h = texture->height();
    const SDL_Rect dst{x, y, src.w, src.h};
    SDL_RenderCopy(renderer, texture->handle(), &src, &dst);
}

/// One frame of a button sheet, whose frames lie side by side.
void blit_frame(SDL_Renderer* renderer, render::SpriteCache& sprites, const std::string& id,
                const ui::Rect& box, bool down) {
    blit(renderer, sprites, id, box.x, box.y, {down ? box.w : 0, 0, box.w, box.h});
}

void draw_good(SDL_Renderer* renderer, render::SpriteCache& sprites, const std::string& good,
               int x, int y) {
    const std::string icon = "ui.d_ui.comm." + good;
    blit(renderer, sprites, sprites.entry(icon) ? icon : "ui.d_ui.comm._unk", x, y);
}

/// Where an input's icon and its count go, across the row. The inputs sit
/// against the arrow.
std::pair<int, int> input_x(int index, int count) {
    if (count == 1) return {39, 31};
    if (count == 2) return index == 0 ? std::pair{18, 10} : std::pair{59, 51};
    return {8 + index * kInputStep, index * kInputStep};
}

/// The three buttons of a line, left to right, within its row.
ui::Rect line_button(int row_y, int index) { return {110 + 4 + index * 18, row_y + 22, 14, 14}; }

std::string filled(std::string text, const std::string& token, int value) {
    ui::replace_token(text, token, std::to_string(value));
    return text;
}

}  // namespace

ProductionWindow::ProductionWindow(const data::DataRegistry& registry,
                                   sim::GameSession& session, render::SpriteCache& sprites,
                                   audio::AudioSystem& audio, int region, int x, int y,
                                   SDL_Point anchor)
    : registry_(&registry),
      session_(&session),
      sprites_(&sprites),
      audio_(&audio),
      region_(region),
      x_(x),
      y_(y),
      position_{anchor.x - kWidth / 2, anchor.y} {
    if (const world::PlacedBuilding* shop = session.workshop_at(region, x, y))
        lines_ = static_cast<int>(session.workings(region, *shop).lines.size());
    position_.y -= (kTop + lines_ * kLineH + kBuyH) / 2;
}

bool ProductionWindow::owned_by_player() const {
    const world::PlacedBuilding* shop = session_->workshop_at(region_, x_, y_);
    return shop && shop->owner == session_->human().number;
}

void ProductionWindow::layout(ui::Rect canvas) {
    canvas_ = canvas;
    const world::PlacedBuilding* shop = session_->workshop_at(region_, x_, y_);
    if (shop) lines_ = static_cast<int>(session_->workings(region_, *shop).lines.size());
    const int height =
        kTop + lines_ * kLineH + (shop && shop->owner == 0 ? kBuyH : kOwnedH);
    position_.x = std::clamp(position_.x, 0, std::max(0, canvas.w - kWidth));
    position_.y = std::clamp(position_.y, 0, std::max(0, canvas.h - height));
    bounds_ = {position_.x, position_.y, kWidth, height};
}

ui::Rect ProductionWindow::at(int x, int y, int w, int h) const {
    return {bounds_.x + x, bounds_.y + y, w, h};
}

ui::Rect ProductionWindow::purchase_box() const {
    return at(15, kTop + lines_ * kLineH + 11, 151, 23);
}

ProductionWindow::Button ProductionWindow::button_at(int x, int y) const {
    if (at(225, 12, 28, 27).contains(x, y)) return {Part::Close, ""};
    const world::PlacedBuilding* shop = session_->workshop_at(region_, x_, y_);
    if (!shop) return {};
    if (shop->owner == 0)
        return purchase_box().contains(x, y) ? Button{Part::Purchase, ""} : Button{};
    if (!owned_by_player()) return {};
    const sim::Member member = session_->workings(region_, *shop);
    for (std::size_t i = 0; i < member.lines.size(); ++i) {
        const int row = kTop + static_cast<int>(i) * kLineH;
        const Part parts[] = {Part::Off, Part::Auto, Part::Active};
        for (int b = 0; b < 3; ++b) {
            const ui::Rect box = line_button(row, b);
            if (at(kListX + box.x, box.y, box.w, box.h).contains(x, y))
                return {parts[b], member.lines[i].commodity};
        }
    }
    return {};
}

const char* ProductionWindow::take_refusal() { return std::exchange(refusal_, nullptr); }

void ProductionWindow::render(SDL_Renderer* renderer, ui::FontCache& fonts) const {
    const world::PlacedBuilding* shop = session_->workshop_at(region_, x_, y_);
    if (!shop) return;
    const sim::Member member = session_->workings(region_, *shop);
    const int lines = static_cast<int>(member.lines.size());
    const int foot = bounds_.y + kTop + lines * kLineH;

    blit(renderer, *sprites_, "ui.a_ui.prod.back", bounds_.x, bounds_.y,
         {0, 0, kWidth, kTop + lines * kLineH});
    draw_text(renderer, fonts.get("seri", 11), registry_->building(shop->id).name,
              at(32, 13, 193, 20), kGold, Across::Centre);
    if (const render::Texture* quit = sprites_->get("ui.a_ui.stdc.quit")) {
        const SDL_Rect src{held_.part == Part::Close ? 28 : 0, 0, 28, 27};
        const SDL_Rect dst = at(225, 12, 28, 27).to_sdl();
        SDL_RenderCopy(renderer, quit->handle(), &src, &dst);
    }

    // The building's money, its owner and the heading of the list.
    blit(renderer, *sprites_, "ui.a_ui.prod.cash", bounds_.x + 32, bounds_.y + 52);
    draw_text(renderer, fonts.get("clea", 8), std::to_string(member.cash), at(33, 53, 45, 11),
              kWhite, Across::Right);
    blit(renderer, *sprites_, "ui.a_ui.stdc.coin", bounds_.x + 18, bounds_.y + 53,
         {0, 0, 12, 12});
    std::string owner = registry_->text("prod.labl.inde");
    for (const sim::Player& player : session_->players())
        if (player.number == shop->owner) owner = player.family;
    draw_text(renderer, fonts.get("sans", 10), owner, at(93, 48, 156, 26), kGold);
    draw_text(renderer, fonts.get("sans", 10), registry_->text("prod.labl.prod"),
              at(14, 71, 219, 20), kWhite);

    const data::Episode& episode = registry_->episode(session_->episode_id());
    for (int i = 0; i < lines; ++i) {
        const sim::Line& line = member.lines[static_cast<std::size_t>(i)];
        const int top = bounds_.y + kTop + i * kLineH;
        const int left = bounds_.x + kListX;

        const auto& inputs = episode.commodities.at(line.commodity).inputs;
        const int count = static_cast<int>(inputs.size());
        for (int n = 0; n < count && n < 3; ++n) {
            const data::RecipeInput& input = inputs[static_cast<std::size_t>(n)];
            const auto [icon_x, label_x] = input_x(n, count);
            draw_good(renderer, *sprites_, input.commodity, left + icon_x, top + 3);
            const auto missing = line.missing.find(input.commodity);
            const int have = input.amount - (missing != line.missing.end() ? missing->second : 0);
            std::string text = filled(registry_->text("prod.labl.reci"), "[1 need-lack]", have);
            text = filled(std::move(text), "[2 need]", input.amount);
            const Across across = n == 0 ? Across::Left
                                  : n == 1 ? Across::Centre
                                           : Across::Right;
            draw_text(renderer, fonts.get("clea", 8), text,
                      {left + label_x, top + (n == 0 ? 25 : 26), 39, 14}, kWhite, across);
        }

        // How much of the unit in hand is done.
        blit(renderer, *sprites_, "ui.a_ui.prod.oarr", left + 100, top + 4);
        if (line.duration > 0) {
            const int done = kArrowW * (line.duration - line.countdown) / line.duration;
            if (done > 0)
                blit(renderer, *sprites_, "ui.a_ui.prod.barr", left + 100, top + 4,
                     {0, 0, done, 0});
        }

        draw_good(renderer, *sprites_, line.commodity, left + 190, top + 3);
        // How the line stands, coloured by whether it is working.
        const char* state = line.automatic && shop->owner != 0 ? "prod.labl.auto"
                            : line.on                          ? "prod.labl.acti"
                                                               : "prod.labl.inac";
        draw_text(renderer, fonts.get("sans", 8), registry_->text(state),
                  {left + 183, top + 26, 37, 14}, line.on ? kWorking : kIdle, Across::Centre);

        // Which way the line is set; only its owner has the buttons.
        if (!owned_by_player()) continue;
        const char* sheets[] = {"ui.a_ui.prod.ibut", "ui.a_ui.prod.abut", "ui.a_ui.prod.pbut"};
        const int chosen = line.automatic ? 1 : line.on ? 2 : 0;
        for (int b = 0; b < 3; ++b) {
            const ui::Rect box = line_button(top, b);
            blit_frame(renderer, *sprites_, sheets[b], {left + box.x, box.y, box.w, box.h},
                       b == chosen);
        }
    }

    if (shop->owner != 0) {
        blit(renderer, *sprites_, "ui.a_ui.prod.weeb", bounds_.x, foot);
        return;
    }
    blit(renderer, *sprites_, "ui.a_ui.prod.bigb", bounds_.x, foot);
    const ui::Rect buy = purchase_box();
    blit_frame(renderer, *sprites_, "ui.a_ui.prod.purc", buy, held_.part == Part::Purchase);
    draw_text(renderer, fonts.get("sans", 10), registry_->text("prod.labl.purc"),
              {buy.x + 5, buy.y + 1, 140, 19}, kWhite, Across::Centre);
    draw_text(renderer, fonts.get("clea", 8),
              filled(registry_->text("prod.labl.purp"), "[1 price]",
                     session_->purchase_price(shop->id)),
              {bounds_.x + 168, foot + 11, 81, 19}, kWhite, Across::Centre);
}

std::string ProductionWindow::hint(int x, int y) const {
    const world::PlacedBuilding* shop = session_->workshop_at(region_, x_, y_);
    if (!shop || !bounds_.contains(x, y)) return "";
    if (at(18, 52, 62, 13).contains(x, y)) return registry_->text("prod.hint._coi");
    const Button button = button_at(x, y);
    switch (button.part) {
        case Part::Purchase: return registry_->text("prod.hint._pur");
        case Part::Off:      return registry_->text("prod.hint._off");
        case Part::Auto:     return registry_->text("prod.hint._aut");
        case Part::Active:   return registry_->text("prod.hint._act");
        default:             break;
    }

    const sim::Member member = session_->workings(region_, *shop);
    const data::Episode& episode = registry_->episode(session_->episode_id());
    const std::string culture = session_->world().region(region_).culture_set();
    const int row = y - bounds_.y - kTop;
    if (row < 0 || row >= static_cast<int>(member.lines.size()) * kLineH) return "";
    const sim::Line& line = member.lines[static_cast<std::size_t>(row / kLineH)];
    const int left = x - bounds_.x - kListX;
    const int down = row % kLineH;
    const auto inside = [&](int bx, int by, int w, int h) {
        return left >= bx && left < bx + w && down >= by && down < by + h;
    };

    const auto& inputs = episode.commodities.at(line.commodity).inputs;
    const int count = static_cast<int>(inputs.size());
    for (int n = 0; n < count && n < 3; ++n) {
        const data::RecipeInput& input = inputs[static_cast<std::size_t>(n)];
        const auto [icon_x, label_x] = input_x(n, count);
        if (inside(icon_x, 3, 23, 23))
            return commodity_hint(*registry_, episode, culture, input.commodity);
        if (inside(label_x, 25, 39, 15)) {
            const auto missing = line.missing.find(input.commodity);
            const int have = input.amount - (missing != line.missing.end() ? missing->second : 0);
            std::string text = filled(registry_->text("prod.hint._rec"), "[1:#]", have);
            return filled(std::move(text), "[2:#]", input.amount);
        }
    }
    if (inside(100, 4, 83, 20)) return registry_->text("prod.hint._arr");
    if (inside(190, 3, 23, 23))
        return commodity_hint(*registry_, episode, culture, line.commodity);
    return registry_->text(line.on ? "prod.hint.acti" : "prod.hint.inac");
}

bool ProductionWindow::handle_event(const SDL_Event& e) {
    switch (e.type) {
        case SDL_MOUSEWHEEL:
            return bounds_.contains(e.wheel.mouseX, e.wheel.mouseY);
        case SDL_MOUSEBUTTONDOWN:
            if (!bounds_.contains(e.button.x, e.button.y)) return false;
            if (e.button.button == SDL_BUTTON_LEFT) {
                held_ = button_at(e.button.x, e.button.y);
                if (held_.part != Part::None) audio_->button_down();
                // Anywhere else picks the window up.
                dragging_ = held_.part == Part::None;
                grab_ = {e.button.x - bounds_.x, e.button.y - bounds_.y};
            }
            return true;
        case SDL_MOUSEMOTION:
            if (!dragging_) return false;
            position_ = {e.motion.x - grab_.x, e.motion.y - grab_.y};
            layout(canvas_);
            return true;
        case SDL_MOUSEBUTTONUP: {
            if (e.button.button != SDL_BUTTON_LEFT) return bounds_.contains(e.button.x, e.button.y);
            if (dragging_) {
                dragging_ = false;
                return true;
            }
            if (held_.part == Part::None) return bounds_.contains(e.button.x, e.button.y);
            const Button pressed = std::exchange(held_, {});
            const Button released = button_at(e.button.x, e.button.y);
            if (released.part != pressed.part || released.commodity != pressed.commodity)
                return true;
            audio_->button_up();
            switch (pressed.part) {
                case Part::Close:
                    close_requested_ = true;
                    break;
                case Part::Purchase:
                    refusal_ = session_->buy_workshop(region_, x_, y_);
                    if (!refusal_) audio_->play(audio::Cue::Spend);
                    layout(canvas_);  // the strip under an owned one is shorter
                    break;
                case Part::Off:
                case Part::Auto:
                case Part::Active:
                    refusal_ = session_->set_line(
                        region_, x_, y_, pressed.commodity,
                        pressed.part == Part::Off    ? sim::LineMode::Off
                        : pressed.part == Part::Auto ? sim::LineMode::Auto
                                                     : sim::LineMode::Active);
                    break;
                case Part::None:
                    break;
            }
            return true;
        }
        default:
            return false;
    }
}

}  // namespace opente::gameplay
