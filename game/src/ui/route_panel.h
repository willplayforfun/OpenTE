#pragma once

// The route editor, down the left side: the route's name, its stops with what a
// merchant leaves each with, and the goods of the picked stop's market. It only
// shows what it is given and reports what is clicked.

#include <functional>
#include <string>
#include <vector>

#include "audio/audio_system.h"
#include "data/registry.h"
#include "render/sprite_cache.h"
#include "ui/scroll_area.h"
#include "ui/widget.h"

namespace opente::ui {

/// What a square of goods stands for, shown by the colour of its border.
enum class GoodMark {
    Carried,  // held and not for sale: the picture's own white
    Selling,  // on offer at a market: red
    Buying    // still to be bought: blue
};

/// A small picture: a good or a guard.
struct RouteIcon {
    std::string id;    // of the good or guard
    std::string icon;  // sprite id
    std::string name;
    GoodMark mark = GoodMark::Carried;
};

struct RouteStopRow {
    std::string market;       // what the market button reads
    std::string transporter;  // sprite id; empty if none is picked
    std::vector<RouteIcon> guards;  // at most four
    std::vector<RouteIcon> cargo;   // one for each unit
    int capacity = 0;
};

struct RouteGoodRow {
    std::string id;
    std::string name;
    std::string icon;
    int quantity = 0;  // on offer
    int price = 0;
    int base = 0;
    int wanted = 0;  // coins waiting to be spent on it
    bool demanded = false;
    bool produced = false;
};

struct RouteView {
    std::string name;
    std::vector<RouteStopRow> stops;
    int selected = -1;  // the stop whose market is shown below
    bool folded = false;
    std::string market;
    std::vector<RouteGoodRow> goods;
    std::vector<std::string> routes;  // the saved ones, by name
};

struct MenuItem {
    std::string text;
    std::string hint;
    bool usable = true;  // otherwise in red, and not to be picked
};

class RoutePanel : public Widget {
public:
    RoutePanel(const data::DataRegistry& registry, render::SpriteCache& sprites,
               audio::AudioSystem& audio);

    void set_view(RouteView view);
    /// Pops up a list by a stop's button, with the item `current` marked.
    /// `choose` gets the place of the item and whether Shift was held.
    void open_menu(std::vector<MenuItem> items, int stop, bool below_transporter,
                   int current, std::function<void(int item, bool shift)> choose);
    void close_menu() { menu_.clear(); }
    /// Brings a stop into view.
    void show_stop(int stop);
    /// Whether the name is being typed, so that keys belong to it.
    bool typing() const { return typing_; }

    std::function<void()> on_new;
    std::function<void()> on_save;
    std::function<void()> on_delete;
    std::function<void()> on_add_stop;
    std::function<void()> on_center;
    std::function<void()> on_fold;
    std::function<void(int route)> on_pick_route;
    std::function<void(const std::string& name)> on_rename;
    std::function<void(int stop)> on_select_stop;
    std::function<void(int stop)> on_market_button;
    std::function<void(int stop)> on_transporter_button;
    std::function<void(int stop, int slot, bool shift)> on_guard_slot;
    std::function<void(int stop, const std::string& good)> on_cargo;
    std::function<void(const std::string& good, bool add)> on_good;

    /// The status bar's text for a screen point; empty if it has none.
    std::string hint(int x, int y) const;
    /// Whether a screen point is on the name of the market listed below, with
    /// nothing over it.
    bool over_market_name(int x, int y) const;
    void update(float dt);

    void layout(Rect window_bounds) override;
    void render(SDL_Renderer* renderer, FontCache& fonts) const override;
    bool handle_event(const SDL_Event& e) override;

private:
    // Market is the listed market's name, which centres on it as Center does.
    enum class Button { None, List, New, Save, Delete, Add, Fold, Center, Market };

    Rect at(const Rect& r) const;  // panel to screen
    Rect stops_rect() const;
    Rect goods_rect() const;
    Rect stop_rect(std::size_t stop) const;
    /// Where a stop's goods start, from its top, and how tall they are.
    int cargo_top() const;
    int cargo_height(const RouteStopRow& row) const;
    int stop_height(const RouteStopRow& row) const;
    int stop_top(std::size_t stop) const;  // in the list, unscrolled
    Rect market_button(const Rect& stop) const;
    Rect menu_rect() const;
    Rect route_list_rect() const;
    Button button_at(int x, int y) const;
    void set_scrolls();
    bool menu_event(const SDL_Event& e);
    void click_stop(int x, int y, bool shift);

    void render_stop(SDL_Renderer* renderer, FontCache& fonts, std::size_t stop) const;
    void render_good(SDL_Renderer* renderer, FontCache& fonts, const RouteGoodRow& good,
                     const Rect& row) const;

    const data::DataRegistry* registry_;
    render::SpriteCache* sprites_;
    audio::AudioSystem* audio_;

    RouteView view_;
    bool typing_ = false;
    bool listing_ = false;  // the list of routes is down
    Button pressed_ = Button::None;

    std::vector<MenuItem> menu_;
    int menu_stop_ = 0;
    bool menu_low_ = false;
    int marked_ = 0;            // the menu item lit
    std::string picked_good_;   // the goods row lit
    std::function<void(int, bool)> choose_;

    ScrollArea stop_scroll_;
    ScrollArea good_scroll_;
    ScrollArea menu_scroll_;
    ScrollArea route_scroll_;
    int extra_h_ = 0;  // height beyond the art's
};

}  // namespace opente::ui
