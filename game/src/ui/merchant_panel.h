#pragma once

// The Merchants panel, down the left side like the build menu. It has two
// views: the roster, one line for each merchant the player employs, and the
// merchants on offer, from which one is hired.

#include <functional>
#include <string>
#include <vector>

#include "audio/audio_system.h"
#include "data/registry.h"
#include "render/sprite_cache.h"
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
};

class MerchantPanel : public Widget {
public:
    enum class View { Roster, Hire };

    MerchantPanel(const data::DataRegistry& registry, render::SpriteCache& sprites,
                  audio::AudioSystem& audio);

    void set_candidates(std::vector<CandidateRow> rows, int price);
    void set_roster(std::vector<RosterRow> rows);
    void show(View view);
    /// Picks a merchant's roster line.
    void select(int merchant) { selected_ = merchant; }

    /// Gets the picked candidate, or -1 if none is.
    std::function<void(int candidate)> on_hire;
    /// Gets the merchant of the picked roster line.
    std::function<void(int merchant)> on_center;

    /// The status bar's text for a screen point; empty if it has none. Two lines
    /// are separated by a newline.
    std::string hint(int x, int y) const;
    /// Repeats a held scroll arrow. Call once a frame.
    void update(float dt) { scroll_.update(dt); }

    void layout(Rect window_bounds) override;
    void render(SDL_Renderer* renderer, FontCache& fonts) const override;
    bool handle_event(const SDL_Event& e) override;

private:
    enum class Button {
        None, Hire, ShowRoster, FoldAll, Center, Orders, NewMerchant, Reset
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
    Hit pressed_;
    int extra_h_ = 0;  // height beyond the art's
};

}  // namespace opente::ui
