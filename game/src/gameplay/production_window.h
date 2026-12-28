#pragma once

#include <string>

#include "gameplay/map_window.h"

namespace opente::gameplay {

/// The window a click on a workshop opens: its lines, what each needs and how
/// far along it is, its money and owner, and a button to buy it while nobody
/// owns it. See spec/ui.md "Production window".
class ProductionWindow : public MapWindow {
public:
    ProductionWindow(const Context& context, const Place& place, SDL_Point anchor);

    void render(SDL_Renderer* renderer, ui::FontCache& fonts) const override;
    std::string hint(int x, int y) const override;

private:
    // Off, automatic and active belong to a line.
    enum ButtonId { kPurchase = kFirstOwnButton, kOff, kAuto, kActive };

    SDL_Point size() const override;
    bool gone() const override { return !shop(); }
    Button button_at(int x, int y) const override;
    void click(const Button& button) override;

    /// The workshop; null if it is gone.
    const world::PlacedBuilding* shop() const;
    bool owned_by_player() const;
    ui::Rect purchase_box() const;
};

}  // namespace opente::gameplay
