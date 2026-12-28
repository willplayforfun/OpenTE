#pragma once

#include <string>

#include "gameplay/map_window.h"

namespace opente::gameplay {

/// The window a click on a farm or mine opens: what it makes and how far along
/// the unit in hand is. See spec/ui.md "Resource window".
class ResourceWindow : public MapWindow {
public:
    ResourceWindow(const Context& context, const Place& place, SDL_Point anchor);

    void render(SDL_Renderer* renderer, ui::FontCache& fonts) const override;
    std::string hint(int x, int y) const override;

private:
    SDL_Point size() const override;
    bool gone() const override { return !building(); }

    /// The good it makes, "" if the episode has none for it.
    std::string commodity() const;
};

}  // namespace opente::gameplay
