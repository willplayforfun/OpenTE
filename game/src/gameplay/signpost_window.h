#pragma once

#include <functional>
#include <optional>
#include <string>

#include "gameplay/map_window.h"

namespace opente::gameplay {

/// The window of a signpost: where it leads, and a button to go there.
class SignpostWindow : public MapWindow {
public:
    struct Content {
        std::string title;   // the signpost's name
        std::string desc;    // sign.labl.desc
        std::string combat;  // how often bandits are met, or that they are not
        std::string force;   // how strong they are; empty with none
        std::string button;  // sign.labl.swit
        Place mate;          // the signpost the button goes to
        std::string id;      // of the signpost
    };

    SignpostWindow(const Context& context, const Place& place, SDL_Point anchor,
                   Content content);

    /// What the window says of a signpost of the region at index `region`;
    /// nothing if the episode gives it no counterpart.
    static std::optional<Content> describe(const Context& context, int region,
                                           const world::SpecialPoint& sign);

    /// Called when the player asks to go to the signpost's counterpart, with the
    /// region it is in and its tile.
    std::function<void(int region, int tx, int ty)> on_travel;

    void render(SDL_Renderer* renderer, ui::FontCache& fonts) const override;

private:
    enum ButtonId { kSwitch = kFirstOwnButton };

    SDL_Point size() const override;
    bool gone() const override { return false; }
    std::vector<const sim::ActiveEvent*> shown_events() const override;
    Button button_at(int x, int y) const override;
    void click(const Button& button) override;

    ui::Rect switch_box() const { return at(15, 155, 226, 24); }

    Content content_;
};

}  // namespace opente::gameplay
