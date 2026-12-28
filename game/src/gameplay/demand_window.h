#pragma once

#include <string>
#include <vector>

#include "gameplay/map_window.h"

namespace opente::gameplay {

/// The window a click on a demand building or dwelling opens: the goods it asks
/// for and how much of each, and the guards it allows. See spec/ui.md "Demand
/// window".
class DemandWindow : public MapWindow {
public:
    DemandWindow(const Context& context, const Place& place, SDL_Point anchor);

    void render(SDL_Renderer* renderer, ui::FontCache& fonts) const override;
    std::string hint(int x, int y) const override;

private:
    SDL_Point size() const override;
    bool gone() const override { return !building(); }
    void place_list() override;

    std::vector<sim::DemandRow> rows() const;
    /// The text under the list, "" if there is none.
    std::string footer() const;
};

}  // namespace opente::gameplay
