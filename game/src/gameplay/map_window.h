#pragma once

// What the windows over the map have in common: each belongs to something on a
// tile, can be dragged about the canvas and has a close button.

#include <SDL.h>

#include <string>
#include <vector>

#include "audio/audio_system.h"
#include "data/registry.h"
#include "gameplay/message_stack.h"
#include "render/font_cache.h"
#include "render/sprite_cache.h"
#include "sim/game_session.h"
#include "ui/scroll_area.h"
#include "ui/widget.h"

namespace opente::gameplay {

enum class Across { Left, Centre, Right };
enum class Down { Top, Middle, Bottom };

/// One line of text in `box`, over a brown shadow one pixel below.
void draw_text(SDL_Renderer* renderer, const render::BitmapFont* font, const std::string& text,
               const ui::Rect& box, SDL_Color color, Across across = Across::Left,
               Down down = Down::Middle);

class MapWindow : public ui::Widget {
public:
    /// What the windows work with, all of which must outlive them.
    struct Context {
        const data::DataRegistry& registry;
        sim::GameSession& session;
        render::SpriteCache& sprites;
        MessageStack& messages;
        audio::AudioSystem& audio;
    };
    /// The tile a window belongs to: for a building, its corner.
    struct Place {
        int region = 0;  // index in the world
        int x = 0;
        int y = 0;
        bool operator==(const Place&) const = default;
    };

    void layout(ui::Rect canvas) override;  // keeps the window on the canvas
    bool handle_event(const SDL_Event& e) override;
    // While something is held it sees events first, so another window under the
    // cursor can't swallow the button release.
    bool wants_event_priority() const override {
        return dragging_ || scrolling_ || held_.id != kNoButton;
    }
    int layer() const override { return 1; }

    /// Follows what the window shows. Call once a frame.
    void update(float dt);

    const Place& place() const { return place_; }
    /// Set by the close button, or when what it belongs to is gone.
    bool close_requested() const { return close_requested_ || gone(); }
    /// The hint for the thing at a point, "" if there is none.
    virtual std::string hint(int /*x*/, int /*y*/) const { return ""; }
    /// What is happening, if a point is on one of the event icons; else "".
    std::string event_hint(int x, int y) const;
    /// The radius the map is to show round the window's market, 0 for none.
    virtual int previewed_radius() const { return 0; }

protected:
    /// A button of the window. Windows number their own from `kFirstOwnButton`.
    struct Button {
        int id = kNoButton;
        std::string commodity;  // of the line it belongs to, if it is a line's
        bool operator==(const Button&) const = default;
    };
    static constexpr int kNoButton = 0;
    static constexpr int kCloseButton = 1;
    static constexpr int kFirstOwnButton = 2;

    /// The window opens with the middle of `opening_size` on `anchor`, a point of
    /// the UI canvas.
    MapWindow(const Context& context, const Place& place, SDL_Point anchor,
              SDL_Point opening_size);

    /// Width and height, which can change while the window is open.
    virtual SDL_Point size() const = 0;
    /// Whether what the window belongs to no longer exists.
    virtual bool gone() const = 0;
    /// Where the close button is, given relative to the window's corner.
    virtual ui::Rect close_box() const { return {225, 12, 28, 27}; }
    /// Which of the window's own buttons is at a point.
    virtual Button button_at(int /*x*/, int /*y*/) const { return {}; }
    /// One of the window's own buttons has been clicked.
    virtual void click(const Button& /*button*/) {}
    /// Sets `list_` for the contents and place of the window, if it has a list.
    virtual void place_list() {}
    /// The mouse has gone down on the list, beside its scrollbar.
    virtual void click_list(int /*x*/, int /*y*/) {}

    /// A rect given relative to the window's corner.
    ui::Rect at(int x, int y, int w, int h) const {
        return {bounds_.x + x, bounds_.y + y, w, h};
    }
    bool held(int button) const { return held_.id == button; }
    /// The building whose corner is the window's tile; null if there is none.
    const world::PlacedBuilding* building() const;

    void draw_close_button(SDL_Renderer* renderer) const;
    /// The events acting on what the window shows: by default, those that
    /// change what its building does.
    virtual std::vector<const sim::ActiveEvent*> shown_events() const;
    /// Where the icon of the event at `index` of those is drawn; there is room
    /// for `kEventSlots`.
    static constexpr int kEventSlots = 3;
    ui::Rect event_box(int index) const { return at(4 + index * 23, 12, 22, 22); }
    /// Their icons, at the top left.
    void draw_event_icons(SDL_Renderer* renderer) const;
    /// The title bar of the windows 256 wide.
    void draw_title(SDL_Renderer* renderer, ui::FontCache& fonts, const std::string& title) const;

    const data::DataRegistry* registry_;
    sim::GameSession* session_;
    render::SpriteCache* sprites_;
    MessageStack* messages_;
    audio::AudioSystem* audio_;

    ui::ScrollArea list_;  // empty in a window without one
    SDL_Point pointer_{-1, -1};
    bool close_requested_ = false;

private:
    Button any_button_at(int x, int y) const;

    Place place_;
    SDL_Point position_;  // top-left
    ui::Rect canvas_;
    Button held_;             // the button the mouse is down on
    bool scrolling_ = false;  // the list's scrollbar is held
    bool dragging_ = false;
    SDL_Point grab_{};  // cursor offset from the corner while dragging
};

}  // namespace opente::gameplay
