#pragma once

// The Merchants panel, down the left side like the build menu. It has three
// views: the roster, one line for each merchant the player employs; one of
// those merchants alone, from which a route is given; and the merchants on
// offer, from which one is hired.

#include <functional>
#include <string>
#include <vector>

#include "audio/audio_system.h"
#include "data/registry.h"
#include "render/sprite_cache.h"
#include "ui/route_panel.h"  // RouteIcon
#include "ui/scroll_area.h"
#include "ui/widget.h"

namespace opente::ui {

struct AbilityEntry {
    std::string icon;  // sprite id
    std::string name;
    std::string description;
};

struct CandidateRow {
    int candidate = 0;  // handed back to `on_hire`
    std::string name;
    AbilityEntry ability;
};

struct RosterRow {
    int merchant = 0;  // handed back to `on_center`
    std::string name;
    std::string picture;  // sprite id of the transporter
    std::string route;
    std::string action;
    std::string earnings;
    std::vector<AbilityEntry> abilities;  // at most four are shown
    int capacity = 0;                     // of the transporter
    std::vector<RouteIcon> cargo;         // one for each unit carried
    std::vector<RouteIcon> guards;        // at most four are shown
    // Shown when the merchant is viewed alone.
    std::string carried_heading;
    std::string order_heading;  // empty without an order to a market
    std::vector<RouteIcon> order_cargo;
    std::string route_name;  // empty without a route
};

class MerchantPanel : public Widget {
public:
    enum class View { Roster, Hire, Single };

    MerchantPanel(const data::DataRegistry& registry, render::SpriteCache& sprites,
                  audio::AudioSystem& audio);

    void set_candidates(std::vector<CandidateRow> rows, int price);
    void set_roster(std::vector<RosterRow> rows);
    /// The saved routes, by name.
    void set_routes(std::vector<std::string> routes);
    void show(View view);
    /// Picks a merchant's roster line.
    void select(int merchant) { selected_ = merchant; }
    int selected() const { return selected_; }

    /// Gets the picked candidate, or -1 if none is.
    std::function<void(int candidate)> on_hire;
    /// Gets the merchant of the picked roster line.
    std::function<void(int merchant)> on_center;
    std::function<void(int merchant)> on_reset;
    std::function<void(int merchant)> on_route;        // the route box
    std::function<void(int merchant)> on_destination;  // the action box
    std::function<void(int merchant, const std::string& route)> on_embark;
    std::function<void(int merchant)> on_clear;
    std::function<void(int merchant, const std::string& good, bool on_offer)> on_drop;

    /// The status bar's text for a screen point; empty if it has none. Two lines
    /// are separated by a newline.
    std::string hint(int x, int y) const;
    /// Repeats a held scroll arrow. Call once a frame.
    void update(float dt) {
        (view_ == View::Single ? route_scroll_ : scroll_).update(dt, *audio_);
    }

    void layout(Rect window_bounds) override;
    void render(SDL_Renderer* renderer, FontCache& fonts) const override;
    bool handle_event(const SDL_Event& e) override;

private:
    enum class Button {
        None, Hire, ShowRoster, FoldAll, Center, Orders, NewMerchant, Reset,
        RouteBox, ActionBox, Embark, ClearOrders, Drop
    };
    struct Hit {
        Button button = Button::None;
        int merchant = -1;  // for a line's own buttons
    };

    Rect candidate_rect(std::size_t index) const;
    Rect list_rect() const;
    int line_height(const RosterRow& row) const;
    /// Where a roster line is, scrolled; it may reach outside the list.
    Rect line_rect(std::size_t index) const;
    void set_scroll();
    Hit button_at(int x, int y) const;
    bool held(Button button, int merchant = -1) const {
        return pressed_.button == button && pressed_.merchant == merchant;
    }
    void click(const Hit& hit);

    void render_hire(SDL_Renderer* renderer, FontCache& fonts) const;
    void render_roster(SDL_Renderer* renderer, FontCache& fonts) const;
    void render_line(SDL_Renderer* renderer, FontCache& fonts, const RosterRow& row,
                     const Rect& line) const;
    void render_single(SDL_Renderer* renderer, FontCache& fonts) const;
    /// The picture, name, earnings and route that head a merchant's entry.
    void render_head(SDL_Renderer* renderer, FontCache& fonts, const RosterRow& row, int x,
                     int y, bool boxes) const;
    void render_cargo(SDL_Renderer* renderer, const std::vector<RouteIcon>& cargo,
                      int capacity, int x, int y, int picked = -1) const;

    /// The merchant viewed alone, or null if it is gone.
    const RosterRow* single() const;
    Rect routes_rect() const;
    Button single_button_at(int x, int y) const;
    void open_single(int merchant);

    const data::DataRegistry* registry_;
    render::SpriteCache* sprites_;
    audio::AudioSystem* audio_;

    View view_ = View::Hire;
    std::vector<CandidateRow> candidates_;
    int price_ = 0;
    int candidate_ = -1;  // the picked one
    std::vector<RosterRow> roster_;
    int selected_ = -1;  // the merchant of the picked line
    bool unfolded_ = true;  // every line at once, by the footer's toggle
    ScrollArea scroll_;
    std::vector<std::string> routes_;
    std::string picked_route_;
    int picked_cargo_ = -1;  // the carried unit to drop
    ScrollArea route_scroll_;
    Hit pressed_;
    int extra_h_ = 0;  // height beyond the art's
};

}  // namespace opente::ui
