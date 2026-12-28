#include "gameplay/market_window.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "gameplay/commodity_hint.h"
#include "render/font_cache.h"
#include "ui/text_layout.h"

namespace opente::gameplay {

namespace {

constexpr int kWidth = 504;
constexpr int kHeight = 431;

constexpr int kRowW = 435;
constexpr int kRowH = 30;
constexpr int kListX = 18, kListY = 120, kListW = 468, kListH = 241;
constexpr int kBarW = 238;     // the population bar
constexpr int kPointerW = 8;
constexpr int kMeterW = 191;   // the demand meter and its fill
constexpr int kFillW = 189;
constexpr int kArrowW = 33;
constexpr int kStripX = 5, kStripY = 390, kStripW = 493, kStripH = 38;
constexpr int kIconGap = 2;
/// The family boxes' places, by family number.
constexpr int kFamilyX[] = {423, 383, 343, 303};
constexpr int kFamilyY = 21;

constexpr SDL_Color kWhite = {255, 255, 255, 255};
constexpr SDL_Color kGold = {252, 193, 66, 255};
constexpr SDL_Color kParchment = {216, 197, 164, 255};
constexpr SDL_Color kBlue = {167, 218, 250, 255};
constexpr SDL_Color kShadow = {63, 56, 48, 255};

enum class Across { Left, Centre, Right };
enum class Down { Top, Middle, Bottom };

/// One line of text in `box`, over a shadow one pixel below.
void draw_text(SDL_Renderer* renderer, const render::BitmapFont* font,
               const std::string& text, const ui::Rect& box, SDL_Color color,
               Across across = Across::Left, Down down = Down::Middle) {
    if (!font || text.empty()) return;
    const int width = font->measure_text(text.c_str());
    const int height = ui::cell_height(*font);
    int x = box.x;
    if (across == Across::Centre) x += (box.w - width) / 2;
    else if (across == Across::Right) x += box.w - width;
    int top = box.y;
    if (down == Down::Middle) top += (box.h - height) / 2;
    else if (down == Down::Bottom) top += box.h - height;
    const int baseline = top + font->ascender();
    font->draw_text(renderer, text.c_str(), x, baseline + 1, kShadow);
    font->draw_text(renderer, text.c_str(), x, baseline, color);
}

/// Wrapped text from the top of `box`, or centred in it.
void draw_wrapped(SDL_Renderer* renderer, const render::BitmapFont* font,
                  const std::string& text, const ui::Rect& box, SDL_Color color, bool centre) {
    if (!font || text.empty()) return;
    const std::vector<std::string> lines = ui::wrap_text(*font, text, box.w);
    const int height = ui::cell_height(*font);
    int y = box.y;
    if (centre) y += (box.h - height * static_cast<int>(lines.size())) / 2;
    for (const std::string& line : lines) {
        draw_text(renderer, font, line, {box.x, y, box.w, height}, color,
                  centre ? Across::Centre : Across::Left, Down::Top);
        y += height;
    }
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

/// The last `w` pixels of a sprite, where they lie when all of it is drawn at
/// (x, y).
void blit_right(SDL_Renderer* renderer, render::SpriteCache& sprites, const std::string& id,
                int x, int y, int w) {
    const render::Texture* texture = sprites.get(id);
    if (!texture) return;
    const int shown = std::min(w, texture->width());
    const int cut = texture->width() - shown;
    const SDL_Rect src{cut, 0, shown, texture->height()};
    const SDL_Rect dst{x + cut, y, shown, texture->height()};
    SDL_RenderCopy(renderer, texture->handle(), &src, &dst);
}

/// One frame of a button sheet, whose frames lie side by side.
void blit_frame(SDL_Renderer* renderer, render::SpriteCache& sprites, const std::string& id,
                const ui::Rect& box, int frame) {
    const render::Texture* texture = sprites.get(id);
    if (!texture) return;
    const SDL_Rect src{frame * box.w, 0, box.w, box.h};
    const SDL_Rect dst = box.to_sdl();
    SDL_RenderCopy(renderer, texture->handle(), &src, &dst);
}

/// Where the living standard lies between decline (0) and growth (1).
double growth_share(const sim::GameSession& session, const data::DataRegistry& registry,
                    const sim::Market& market) {
    const data::Episode& episode = registry.episode(session.episode_id());
    const double low = episode.decline_threshold, high = episode.growth_threshold;
    const double standard = session.economy().living_standard(market);
    if (standard >= high) return 1.0;
    if (standard <= low) return 0.0;
    return (standard - low) / (high - low);
}

}  // namespace

MarketWindow::MarketWindow(const data::DataRegistry& registry, sim::GameSession& session,
                           render::SpriteCache& sprites, audio::AudioSystem& audio, int region,
                           int x, int y, SDL_Point anchor)
    : registry_(&registry),
      session_(&session),
      sprites_(&sprites),
      audio_(&audio),
      region_(region),
      x_(x),
      y_(y),
      position_{anchor.x - kWidth / 2, anchor.y - kHeight / 2} {}

const sim::Market* MarketWindow::market() const {
    for (const sim::Market& market : session_->economy().markets())
        if (market.region == region_ && market.x == x_ && market.y == y_) return &market;
    return nullptr;
}

std::string MarketWindow::name(const sim::Market& market) const {
    for (const world::PlacedBuilding& b : session_->world().region(market.region).buildings())
        if (b.x == market.x && b.y == market.y && !b.name.empty()) return b.name;
    return registry_->building(market.id).name;
}

std::vector<std::string> MarketWindow::rows(const sim::Market& market) const {
    const sim::Economy& economy = session_->economy();
    std::vector<std::pair<int, std::string>> keyed;
    for (const auto& [good, state] : market.goods) {
        int key = 4;
        if (market.dwellings > 0 && economy.dwellings_want(good)) key = 0;
        else if (economy.demanded(market, good)) key = 1;
        else if (economy.produced(market, good)) key = 2;
        keyed.emplace_back(key, good);
    }
    std::sort(keyed.begin(), keyed.end());
    std::vector<std::string> goods;
    for (auto& [key, good] : keyed) goods.push_back(std::move(good));
    return goods;
}

void MarketWindow::layout(ui::Rect canvas) {
    canvas_ = canvas;
    position_.x = std::clamp(position_.x, 0, std::max(0, canvas.w - kWidth));
    position_.y = std::clamp(position_.y, 0, std::max(0, canvas.h - kHeight));
    bounds_ = {position_.x, position_.y, kWidth, kHeight};
    update(0.0f);
}

void MarketWindow::update(float dt) {
    const sim::Market* shown = market();
    if (!shown) return;
    if (!shown->goods.count(selected_)) selected_.clear();
    list_.set(at(kListX, kListY, kListW, kListH),
              static_cast<int>(shown->goods.size()) * kRowH, kRowH);
    list_.update(dt);
}

ui::Rect MarketWindow::at(int x, int y, int w, int h) const {
    return {bounds_.x + x, bounds_.y + y, w, h};
}

MarketWindow::Button MarketWindow::button_at(int x, int y) const {
    if (at(469, 24, 28, 27).contains(x, y)) return Button::Close;
    if (at(344, 62, 14, 14).contains(x, y) && session_->upgrade_for(region_, x_, y_))
        return Button::Upgrade;
    return Button::None;
}

std::string MarketWindow::row_at(int x, int y) const {
    const sim::Market* shown = market();
    const ui::Rect& box = list_.box();
    if (!shown || !box.contains(x, y) || x >= box.x + kRowW) return "";
    const int index = (y - box.y + list_.offset()) / kRowH;
    const std::vector<std::string> goods = rows(*shown);
    return index < static_cast<int>(goods.size()) ? goods[static_cast<std::size_t>(index)] : "";
}

std::vector<MarketWindow::Icon> MarketWindow::queue_icons(const sim::Market& market) const {
    std::vector<Icon> icons;
    const auto found = market.goods.find(selected_);
    if (found == market.goods.end()) return icons;

    // The icon and second hint line of a building or merchant, by its number in
    // the economy; merchants' numbers are below zero.
    const auto trader = [&](int number, const std::string& queue) {
        Icon icon;
        if (number < 0) {
            const auto index = static_cast<std::size_t>(-number - 1);
            if (index >= session_->merchants().size()) return icon;
            const sim::Merchant& merchant = session_->merchants()[index];
            icon.sprite = "ui.a_ui.mark.qmer.pla" +
                          std::to_string(session_->colour_of(merchant.owner));
            const sim::Player* owner = session_->find_player(merchant.owner);
            icon.hint = registry_->text(queue) + "\n" + merchant.name +
                        (owner ? " (" + owner->family + ")" : "");
            return icon;
        }
        for (const sim::Member& member : market.members) {
            if (member.number != number) continue;
            icon.sprite = "ui.a_ui.mark.qbui.pla" +
                          std::to_string(session_->colour_of(member.owner));
            const data::Building& type = registry_->building(member.id);
            // Farms and mines can never be owned, so they are only named.
            std::string who = type.name;
            if (type.type != "bres") {
                who = registry_->text(member.owner ? "mark.hint.owne" : "mark.hint.inde");
                ui::replace_token(who, "[1 bldg]", type.name);
                const sim::Player* owner = session_->find_player(member.owner);
                ui::replace_token(who, "[2 owner]", owner ? owner->family : "");
            }
            icon.hint = registry_->text(queue) + "\n" + who;
        }
        return icon;
    };
    const auto place = [&](Icon icon, int x, bool from_right) {
        const data::SpriteEntry* art = sprites_->entry(icon.sprite);
        if (!art) return x;
        const int left = from_right ? x - art->width : x;
        icon.box = at(left, kStripY + (kStripH - art->height) / 2, art->width, art->height);
        icons.push_back(std::move(icon));
        return from_right ? left - kIconGap : left + art->width + kIconGap;
    };

    // Buyers stand on the right, the next to be served outermost.
    int x = kStripX + kStripW;
    for (int buyer : found->second.buyers) {
        if (buyer == sim::kLocalConsumer) {
            std::string town = registry_->text("mark.hint.town");
            ui::replace_token(town, "[1 market]", name(market));
            x = place({{}, "ui.a_ui.mark.qbui.pla0",
                       registry_->text("mark.hint.buyq") + "\n" + town},
                      x, true);
        } else {
            x = place(trader(buyer, "mark.hint.buyq"), x, true);
        }
    }
    // Units on offer stand on the left, the next to be sold innermost.
    x = kStripX;
    const auto& sellers = found->second.sellers;
    for (auto offer = sellers.rbegin(); offer != sellers.rend(); ++offer)
        x = place(trader(offer->seller, "mark.hint.selq"), x, false);
    return icons;
}

void MarketWindow::draw_header(SDL_Renderer* renderer, ui::FontCache& fonts,
                               const sim::Market& market) const {
    const render::BitmapFont* small = fonts.get("sans", 8);
    const auto label = [&](const std::string& key, int x, int y, int w, int h, Across across,
                           Down down = Down::Middle) {
        draw_text(renderer, small, registry_->text(key), at(x, y, w, h), kParchment, across,
                  down);
    };

    draw_text(renderer, fonts.get("seri", 11), name(market), at(13, 20, 273, 20), kGold,
              Across::Centre);

    std::string founded = registry_->text("mark.labl.foun");
    const int year = session_->year_of(market.founded);
    std::string date = registry_->text(year < 0 ? "uist.misc.dat0" : "uist.misc.dat1");
    ui::replace_token(date, "[1]", std::to_string(std::abs(year)));
    ui::replace_token(founded, "[1:Date]", date);
    const sim::Player* founder = session_->find_player(market.founder);
    ui::replace_token(founded, "[2:Name]", founder ? founder->family : "");
    draw_text(renderer, small, founded, at(4, 38, 297, 14), kParchment, Across::Centre);

    const int pointer = static_cast<int>(growth_share(*session_, *registry_, market) *
                                         (kBarW - kPointerW));
    blit(renderer, *sprites_, "ui.a_ui.mark.popi", bounds_.x + 30 + pointer, bounds_.y + 53);
    label("mark.labl.popu", 55, 65, 137, 15, Across::Right);
    draw_text(renderer, fonts.get("clea", 12), std::to_string(market.dwellings),
              at(198, 63, 33, 15), kWhite);

    // There are no merchants yet, so every family has none here.
    for (const sim::Player& player : session_->players()) {
        if (player.number < 1 || player.number > 4) continue;
        const int x = kFamilyX[player.number - 1];
        blit(renderer, *sprites_, "ui.a_ui.mark.pla" + std::to_string(player.colour),
             bounds_.x + x, bounds_.y + kFamilyY);
        draw_text(renderer, small, "0", at(x + 12, kFamilyY + 17, 23, 17), kWhite,
                  Across::Centre);
    }

    blit_frame(renderer, *sprites_, "ui.a_ui.stdc.quit", at(469, 24, 28, 27),
               pressed_ == Button::Close ? 1 : 0);
    if (const auto upgrade = session_->upgrade_for(region_, x_, y_)) {
        blit_frame(renderer, *sprites_, "ui.a_ui.stdc.tbut", at(344, 62, 14, 14),
                   pressed_ == Button::Upgrade ? 1 : 0);
        std::string text = registry_->text("mark.labl." + upgrade->tier);
        ui::replace_token(text, "[1 coins]", std::to_string(upgrade->price));
        draw_wrapped(renderer, small, text, at(360, 54, 139, 24), kWhite, false);
    }

    const std::string ini = "ini.MarketWindow.";
    label(ini + "MStockLabel_Text", 16, 107, 50, 12, Across::Left);
    label(ini + "View2_Text", 81, 107, 90, 12, Across::Left);
    label(ini + "MBasePriceLabel_Text", 251, 96, 60, 12, Across::Right, Down::Bottom);
    label(ini + "MBasePriceLabel2_Text", 251, 107, 60, 12, Across::Right, Down::Bottom);
    label(ini + "MCurrentPriceLabel_Text", 328, 96, 80, 12, Across::Left, Down::Bottom);
    label(ini + "View1_Text", 328, 107, 80, 12, Across::Left, Down::Bottom);
    label(ini + "MDemandLabel_Text", 410, 107, 60, 12, Across::Centre);
}

void MarketWindow::draw_row(SDL_Renderer* renderer, ui::FontCache& fonts,
                            const sim::Market& market, const std::string& good,
                            const ui::Rect& row) const {
    const sim::MarketGood& state = market.goods.at(good);
    const sim::Economy& economy = session_->economy();
    const render::BitmapFont* small = fonts.get("clea", 8);
    const auto cell = [&](int x, int y, int w, int h) {
        return ui::Rect{row.x + x, row.y + y, w, h};
    };
    const auto art = [&](const std::string& id, int x, int y, int w = 0) {
        blit(renderer, *sprites_, id, row.x + x, row.y + y, w);
    };
    const std::string items = "ui.a_ui.comm.item.";

    if (good == selected_) art(items + "sele", 0, 0);
    draw_text(renderer, small, std::to_string(state.sellers.size()), cell(5, 3, 30, 16), kWhite,
              Across::Centre);
    if (economy.demanded(market, good)) art(items + "darr", 7, 18);
    if (economy.produced(market, good)) art(items + "parr", 19, 18);
    const std::string icon = "ui.d_ui.comm." + good;
    art(sprites_->entry(icon) ? icon : "ui.d_ui.comm._unk", 36, 3);
    draw_text(renderer, fonts.get("sans", 10), registry_->commodity(good).name,
              cell(64, 3, 135, 24), kWhite);

    // The arrow grows with how far the price has moved over its history.
    const float trend = state.history.empty() ? 0.0f
                                              : state.history.back() - state.history.front();
    if (std::abs(trend) > 0.0001f) {
        const float strength = std::min((std::abs(trend) - 0.0001f) / 0.3999f, 1.0f);
        const int w = static_cast<int>(kArrowW * strength * 0.666f + kArrowW * 0.334f);
        if (trend < 0) art(items + "pfal", 221, 4, w);
        // The rising arrow keeps its head, at the far end.
        else blit_right(renderer, *sprites_, items + "pris", row.x + 346, row.y + 4, w);
    }

    draw_text(renderer, small, std::to_string(state.base), cell(257, 2, 34, 13), kParchment,
              Across::Right);
    art("ui.a_ui.stdc.coin", 294, 2);
    const int price = static_cast<int>(state.price);
    const SDL_Color ink = price > state.base ? kBlue
                          : price < state.base ? kGold
                                               : kWhite;
    draw_text(renderer, small, std::to_string(price), cell(310, 2, 36, 13), ink);

    // All the money wanting the good, counted in units at the current price.
    const int wanted = state.pool + state.workshop_want + state.merchant_want;
    const int units = price > 0 ? wanted / price : 0;
    art(items + "demb", 205, 14);
    if (units > 0) {
        art(items + "demf", 206, 15);
        for (int i = 1; i <= units; ++i)
            art(items + "demi", 205 + static_cast<int>(static_cast<long long>(kMeterW) * i *
                                                       price / wanted) - 1,
                14);
    } else if (wanted > 0 && price > 0) {
        const int fill = kFillW * wanted / price;
        if (fill > 0) art(items + "demf", 206, 15, fill);
    }
    std::string count = registry_->text("uist.misc.camo");
    ui::replace_token(count, "[1 number]", std::to_string(units));
    draw_text(renderer, small, count, cell(398, 7, 38, 14), kWhite, Across::Centre);
}

void MarketWindow::draw_footer(SDL_Renderer* renderer, ui::FontCache& fonts,
                               const sim::Market& market) const {
    const ui::Rect strip = at(kStripX, kStripY, kStripW, kStripH);
    if (selected_.empty()) {
        const double share = growth_share(*session_, *registry_, market);
        const char* key = share < 0.08   ? "mark.labl.bot1"
                          : share < 0.5  ? "mark.labl.bot2"
                          : share < 0.95 ? "mark.labl.bot3"
                                         : "mark.labl.bot4";
        draw_wrapped(renderer, fonts.get("sans", 9), registry_->text(key), strip, kWhite, true);
        return;
    }
    const SDL_Rect clip = strip.to_sdl();
    SDL_RenderSetClipRect(renderer, &clip);
    for (const Icon& icon : queue_icons(market))
        blit(renderer, *sprites_, icon.sprite, icon.box.x, icon.box.y);
    SDL_RenderSetClipRect(renderer, nullptr);
}

void MarketWindow::render(SDL_Renderer* renderer, ui::FontCache& fonts) const {
    const sim::Market* shown = market();
    if (!shown) return;
    blit(renderer, *sprites_, "ui.a_ui.mark.back", bounds_.x, bounds_.y);
    draw_header(renderer, fonts, *shown);

    const ui::Rect& box = list_.box();
    const SDL_Rect clip = box.to_sdl();
    SDL_RenderSetClipRect(renderer, &clip);
    int y = box.y - list_.offset();
    for (const std::string& good : rows(*shown)) {
        if (y + kRowH > box.y && y < box.y + box.h)
            draw_row(renderer, fonts, *shown, good, {box.x, y, kRowW, kRowH});
        y += kRowH;
    }
    SDL_RenderSetClipRect(renderer, nullptr);
    if (const render::Texture* bar = sprites_->get("ui.a_ui.stdc.vscr"))
        list_.render_bar(renderer, bar->handle());

    draw_footer(renderer, fonts, *shown);
}

const char* MarketWindow::take_refusal() {
    return std::exchange(refusal_, nullptr);
}

int MarketWindow::previewed_radius() const {
    if (button_at(pointer_.x, pointer_.y) != Button::Upgrade) return 0;
    const auto upgrade = session_->upgrade_for(region_, x_, y_);
    return upgrade ? registry_->building(upgrade->building).exclusion_shape_id : 0;
}

std::string MarketWindow::hint(int x, int y) const {
    const sim::Market* shown = market();
    if (!shown || !bounds_.contains(x, y)) return "";
    const auto text = [&](const char* key) { return registry_->text(key); };

    if (at(4, 38, 297, 14).contains(x, y)) return text("mark.hint.foun");
    if (at(296, 18, 169, 42).contains(x, y)) return text("mark.hint.numm");
    if (!selected_.empty())
        for (const Icon& icon : queue_icons(*shown))
            if (icon.box.contains(x, y)) return icon.hint;

    const std::string good = row_at(x, y);
    if (good.empty()) return "";
    const int cx = x - list_.box().x;
    const int cy = (y - list_.box().y + list_.offset()) % kRowH;
    if (cx < 36) {
        if (cy < 18) return text("mark.hint.qtyy");
        return text(cx < 19 ? "mark.hint.dema" : "mark.hint.prod");
    }
    if (cx >= 205 && cx < 396 && cy >= 14) return text("mark.hint.graa");
    if (cx < 200)
        return commodity_hint(
            *registry_, registry_->episode(session_->episode_id()),
            session_->world().region(region_).culture_set(), good);
    if (cx >= 257 && cx < 293) return text("mark.hint.bass");
    if (cx >= 310 && cx < 346) return text("mark.hint.prii");
    if (cx >= 398) return text("mark.hint.cntt");
    return "";
}

bool MarketWindow::handle_event(const SDL_Event& e) {
    switch (e.type) {
        case SDL_MOUSEWHEEL:
            if (!bounds_.contains(e.wheel.mouseX, e.wheel.mouseY)) return false;
            list_.handle_event(e, *audio_);
            return true;
        case SDL_MOUSEBUTTONDOWN: {
            const int x = e.button.x, y = e.button.y;
            if (!bounds_.contains(x, y)) return false;
            if (e.button.button != SDL_BUTTON_LEFT) return true;
            if (list_.handle_event(e, *audio_)) {
                held_ = true;
                return true;
            }
            pressed_ = button_at(x, y);
            if (pressed_ != Button::None) {
                audio_->button_down();
            } else if (const std::string good = row_at(x, y); !good.empty()) {
                selected_ = good == selected_ ? "" : good;
                audio_->play(audio::Cue::ListRow);
            } else if (!list_.box().contains(x, y)) {
                // Anywhere else picks the window up.
                dragging_ = true;
                grab_ = {x - bounds_.x, y - bounds_.y};
            }
            return true;
        }
        case SDL_MOUSEMOTION:
            pointer_ = {e.motion.x, e.motion.y};
            if (held_) return list_.handle_event(e, *audio_);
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
            if (held_) {
                held_ = false;
                list_.handle_event(e, *audio_);
                return true;
            }
            if (dragging_) {
                dragging_ = false;
                return true;
            }
            if (pressed_ != Button::None) {
                if (button_at(e.button.x, e.button.y) == pressed_) {
                    audio_->button_up();
                    if (pressed_ == Button::Close) {
                        close_requested_ = true;
                    } else {
                        refusal_ = session_->upgrade_market(region_, x_, y_);
                        if (!refusal_) audio_->play(audio::Cue::Spend);
                    }
                }
                pressed_ = Button::None;
                return true;
            }
            return bounds_.contains(e.button.x, e.button.y);
        default:
            return false;
    }
}

}  // namespace opente::gameplay
