#pragma once

#include <optional>
#include <string>
#include <vector>

#include "gameplay/map_window.h"

namespace opente::gameplay {

/// The window a click on a market opens: its goods, prices and queues. It reads
/// the market afresh each time it is drawn. See spec/ui.md "Market window".
class MarketWindow : public MapWindow {
public:
    MarketWindow(const Context& context, const Place& place, SDL_Point anchor);

    void render(SDL_Renderer* renderer, ui::FontCache& fonts) const override;
    std::string hint(int x, int y) const override;
    /// The next tier's radius while the pointer is on the upgrade button.
    int previewed_radius() const override;

private:
    enum ButtonId { kUpgrade = kFirstOwnButton };

    /// An icon in the bottom strip, for one buyer or one unit on offer.
    struct Icon {
        ui::Rect box;
        std::string sprite;
        std::string hint;
    };

    SDL_Point size() const override;
    bool gone() const override { return !market(); }
    std::vector<const sim::ActiveEvent*> shown_events() const override;
    ui::Rect close_box() const override { return {469, 24, 28, 27}; }
    Button button_at(int x, int y) const override;
    void click(const Button& button) override;
    void place_list() override;
    void click_list(int x, int y) override;

    const sim::Market* market() const;
    /// What the market can become; nothing if it cannot grow.
    std::optional<sim::Upgrade> upgrade() const;
    ui::Rect upgrade_box() const { return at(344, 62, 14, 14); }
    /// The goods in the order they are listed.
    std::vector<std::string> rows(const sim::Market& market) const;
    /// The good whose row is at a point, "" if none.
    std::string row_at(int x, int y) const;
    std::vector<Icon> queue_icons(const sim::Market& market) const;
    /// The market's own name, or its kind of building if it has none.
    std::string name(const sim::Market& market) const;

    void draw_header(SDL_Renderer* renderer, ui::FontCache& fonts,
                     const sim::Market& market) const;
    void draw_row(SDL_Renderer* renderer, ui::FontCache& fonts, const sim::Market& market,
                  const std::string& good, const ui::Rect& row) const;
    void draw_footer(SDL_Renderer* renderer, ui::FontCache& fonts,
                     const sim::Market& market) const;

    std::string selected_;  // the good whose queues are shown
};

}  // namespace opente::gameplay
