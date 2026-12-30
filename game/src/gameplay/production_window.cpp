#include "gameplay/production_window.h"

#include <utility>

#include "gameplay/commodity_hint.h"
#include "ui/palette.h"
#include "ui/sprite_draw.h"
#include "ui/text_layout.h"

namespace opente::gameplay {

namespace {

using ui::blit;
using ui::blit_frame;
using ui::kGold;
using ui::kWhite;

constexpr int kWidth = 256;
constexpr int kTop = 101;     // the header's height
constexpr int kLineH = 40;
constexpr int kListX = 17;
constexpr int kBuyH = 42;     // the strip under an unowned workshop
constexpr int kOwnedH = 20;   // and under an owned one
constexpr int kArrowW = 83;
constexpr int kInputStep = 31;

constexpr SDL_Color kWorking = ui::kPaleBlue;
constexpr SDL_Color kIdle = {223, 92, 0, 255};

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

/// The height of a workshop's header and lines, above the strip under them.
int rows_height(const sim::GameSession& session, int region, const world::PlacedBuilding* shop) {
    const std::size_t lines = shop ? session.workings(region, *shop).lines.size() : 0;
    return kTop + static_cast<int>(lines) * kLineH;
}

/// The window opens centred as if the workshop had no owner.
SDL_Point opening_size(const MapWindow::Context& context, const MapWindow::Place& place) {
    const world::PlacedBuilding* shop =
        context.session.workshop_at(place.region, place.x, place.y);
    return {kWidth, rows_height(context.session, place.region, shop) + kBuyH};
}

}  // namespace

ProductionWindow::ProductionWindow(const Context& context, const Place& place, SDL_Point anchor)
    : MapWindow(context, place, anchor, opening_size(context, place)) {}

const world::PlacedBuilding* ProductionWindow::shop() const {
    return session_->workshop_at(place().region, place().x, place().y);
}

bool ProductionWindow::owned_by_player() const {
    const world::PlacedBuilding* shown = shop();
    return shown && shown->owner == session_->human().number;
}

SDL_Point ProductionWindow::size() const {
    const world::PlacedBuilding* shown = shop();
    return {kWidth, rows_height(*session_, place().region, shown) +
                        (shown && shown->owner == 0 ? kBuyH : kOwnedH)};
}

ui::Rect ProductionWindow::purchase_box() const {
    return at(15, rows_height(*session_, place().region, shop()) + 11, 151, 23);
}

MapWindow::Button ProductionWindow::button_at(int x, int y) const {
    const world::PlacedBuilding* shown = shop();
    if (!shown) return {};
    if (shown->owner == 0)
        return purchase_box().contains(x, y) ? Button{kPurchase, ""} : Button{};
    if (!owned_by_player()) return {};
    const sim::Member member = session_->workings(place().region, *shown);
    for (std::size_t i = 0; i < member.lines.size(); ++i) {
        const int row = kTop + static_cast<int>(i) * kLineH;
        for (int b = 0; b < 3; ++b) {
            const ui::Rect box = line_button(row, b);
            if (at(kListX + box.x, box.y, box.w, box.h).contains(x, y))
                return {kOff + b, member.lines[i].commodity};
        }
    }
    return {};
}

void ProductionWindow::click(const Button& button) {
    const auto& [region, x, y] = place();
    sim::Result result;
    const auto set = [&](sim::LineMode mode) {
        result = session_->apply(
            {session_->local(),
             sim::command::SetLine{region, x, y, button.commodity, mode}});
    };
    switch (button.id) {
        case kPurchase:
            result = session_->apply(
                {session_->local(), sim::command::BuyWorkshop{region, x, y}});
            if (result.done()) audio_->play(audio::Cue::Spend);
            break;
        case kOff:
            set(sim::LineMode::Off);
            break;
        case kAuto:
            set(sim::LineMode::Auto);
            break;
        case kActive:
            set(sim::LineMode::Active);
            break;
        default:
            break;
    }
    if (result.refusal()) messages_->show(result.refusal());
}

void ProductionWindow::render(SDL_Renderer* renderer, ui::FontCache& fonts) const {
    const world::PlacedBuilding* shown = shop();
    if (!shown) return;
    const sim::Member member = session_->workings(place().region, *shown);
    const int lines = static_cast<int>(member.lines.size());
    const int foot = bounds_.y + kTop + lines * kLineH;

    // As much of the background as there are lines.
    blit_frame(renderer, *sprites_, "ui.a_ui.prod.back", 0,
               {bounds_.x, bounds_.y, kWidth, kTop + lines * kLineH});
    draw_title(renderer, fonts, registry_->building(shown->id).name);

    // The building's money, its owner and the heading of the list.
    blit(renderer, *sprites_, "ui.a_ui.prod.cash", bounds_.x + 32, bounds_.y + 52);
    draw_text(renderer, fonts.get("clea", 8), std::to_string(member.cash), at(33, 53, 45, 11),
              kWhite, Across::Right);
    blit(renderer, *sprites_, "ui.a_ui.stdc.coin", bounds_.x + 18, bounds_.y + 53);
    const sim::Player* owner = session_->find_player(shown->owner);
    draw_text(renderer, fonts.get("sans", 10),
              owner ? owner->family : registry_->text("prod.labl.inde"), at(93, 48, 156, 26),
              kGold);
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
            blit(renderer, *sprites_, ui::commodity_icon(*sprites_, input.commodity),
                 left + icon_x, top + 3);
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
                blit(renderer, *sprites_, "ui.a_ui.prod.barr", left + 100, top + 4, done);
        }

        blit(renderer, *sprites_, ui::commodity_icon(*sprites_, line.commodity), left + 190,
             top + 3);
        // How the line stands, coloured by whether it is working.
        const char* state = line.automatic && shown->owner != 0 ? "prod.labl.auto"
                            : line.on                           ? "prod.labl.acti"
                                                                : "prod.labl.inac";
        draw_text(renderer, fonts.get("sans", 8), registry_->text(state),
                  {left + 183, top + 26, 37, 14}, line.on ? kWorking : kIdle, Across::Centre);

        // Which way the line is set; only its owner has the buttons.
        if (!owned_by_player()) continue;
        const char* sheets[] = {"ui.a_ui.prod.ibut", "ui.a_ui.prod.abut", "ui.a_ui.prod.pbut"};
        const int chosen = line.automatic ? 1 : line.on ? 2 : 0;
        for (int b = 0; b < 3; ++b) {
            const ui::Rect box = line_button(top, b);
            blit_frame(renderer, *sprites_, sheets[b], b == chosen,
                       {left + box.x, box.y, box.w, box.h});
        }
    }

    if (shown->owner != 0) {
        blit(renderer, *sprites_, "ui.a_ui.prod.weeb", bounds_.x, foot);
        return;
    }
    blit(renderer, *sprites_, "ui.a_ui.prod.bigb", bounds_.x, foot);
    const ui::Rect buy = purchase_box();
    blit_frame(renderer, *sprites_, "ui.a_ui.prod.purc", held(kPurchase), buy);
    draw_text(renderer, fonts.get("sans", 10), registry_->text("prod.labl.purc"),
              {buy.x + 5, buy.y + 1, 140, 19}, kWhite, Across::Centre);
    draw_text(renderer, fonts.get("clea", 8),
              filled(registry_->text("prod.labl.purp"), "[1 price]",
                     session_->purchase_price(shown->id)),
              {bounds_.x + 168, foot + 11, 81, 19}, kWhite, Across::Centre);
}

std::string ProductionWindow::hint(int x, int y) const {
    const world::PlacedBuilding* shown = shop();
    if (!shown || !bounds_.contains(x, y)) return "";
    if (at(18, 52, 62, 13).contains(x, y)) return registry_->text("prod.hint._coi");
    switch (button_at(x, y).id) {
        case kPurchase: return registry_->text("prod.hint._pur");
        case kOff:      return registry_->text("prod.hint._off");
        case kAuto:     return registry_->text("prod.hint._aut");
        case kActive:   return registry_->text("prod.hint._act");
        default:        break;
    }

    const sim::Member member = session_->workings(place().region, *shown);
    const data::Episode& episode = registry_->episode(session_->episode_id());
    const std::string culture = session_->world().region(place().region).culture_set();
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

}  // namespace opente::gameplay
