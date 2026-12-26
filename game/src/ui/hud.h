#pragma once

#include <functional>
#include <map>
#include <string>
#include <vector>

#include "render/texture.h"
#include "ui/scaling.h"
#include "ui/widget.h"

namespace opente::data { class DataRegistry; }

namespace opente::ui {

/// Always-visible HUD chrome: the top info bar and the bottom toolbar.
///
/// Every rect below is taken verbatim from the disassembly of the layout
/// constructor `TSilkRoadView` @ 0x53e120 / 0x53e330 — see
/// `documentation/toolbar-re.md` and `extracted/toolbar_rects_raw.txt`. The
/// original game is authored against a fixed 1024×768 canvas, which is also
/// OpenTE's default window size, so the numbers are used as-is. On a wider
/// canvas (see ui/scaling.h) each bar repeats a band of its art, left-anchored
/// widgets stay at the left edge, right-anchored widgets at the right edge and
/// the bottom bar's hint text stays centred.
///
/// Sprites (all from `a_ui,6.{}`, manifest ids `ui.a_ui.<group>.<leaf>`):
///   bart            tool.topb   1024×20   top bar background
///   barb            tool.botb   1024×54   bottom bar background
///   8 mode buttons  tool.<id>   70×33     2-frame strip (35×33 per frame)
///   center strip    tool.butt   370×15    hotkey band decoration
///   coin            stdc.coin   12×12     gold icon (top-right)
///   spee/rena small stdc.down   44×18     2-frame arrow button (22×18/frame)
///
/// Bottom-bar button groups:
///   Toggle group (left 4): play/rout/cons/tech — exactly one can be active at
///     a time; clicking the active button deactivates it. Frame 1 = selected.
///   Action buttons (right 4): terr/regi/worl/game — clicking fires
///     on_mode_clicked but never changes the toggle state. Always frame 0.
class HudBars : public Widget {
public:
    HudBars(SDL_Renderer* renderer, const data::DataRegistry& registry);

    void layout(Rect bounds) override;
    void render(SDL_Renderer* renderer, FontCache& fonts) const override;
    void render_overlay(SDL_Renderer* renderer, FontCache& fonts) const override;
    bool wants_event_priority() const override { return open_popup_ != Popup::None; }
    bool handle_event(const SDL_Event& e) override;

    /// Invoked when any bottom-bar button is clicked. The argument is the
    /// button's 4-letter tag: play/rout/cons/tech/terr/regi/worl/game.
    std::function<void(const std::string&)> on_mode_clicked;

    /// Invoked when the user picks an option from the Game-Speed dropdown.
    /// `code` is the original game's speed code (0 = PAUSE, 0x80 = ½×,
    /// 0x100 = 1×, 0x200 = 2×, 0x400 = 4×); `label` is the menu text
    /// ("PAUSE", "1/2 X", …). The HUD changes NO state itself — the scene
    /// decides what to do (currently a stub; speed isn't implemented yet).
    std::function<void(int code, const std::string& label)> on_speed_selected;

    /// Invoked when the user picks a region from the Region dropdown. The
    /// argument is the index into the list last passed to set_regions().
    std::function<void(int index)> on_region_selected;

    /// Supplies the Region dropdown's contents (one entry per region in the
    /// loaded episode) and which one is currently active. The HUD only
    /// displays this; switching is requested via on_region_selected.
    void set_regions(std::vector<std::string> names, int current_index = 0) {
        regions_        = std::move(names);
        current_region_ = current_index;
    }

    /// Sets which toggle-group button (play/rout/cons/tech) shows as selected.
    /// Pass "" to deactivate all. Has no effect on action buttons.
    void set_active_mode(std::string tag) { active_mode_ = std::move(tag); }
    /// The current view (terr/regi/worl). The Region Map removes the
    /// construction button.
    void set_view(std::string tag) { view_ = std::move(tag); }
    const std::string& active_mode() const { return active_mode_; }

    // Top-bar live-text setters.
    void set_treasury(std::string s)    { treasury_     = std::move(s); }
    void set_speed(std::string s)       { speed_        = std::move(s); }
    void set_region_name(std::string s) { region_name_  = std::move(s); }
    void set_date(std::string s)        { date_         = std::move(s); }

    /// Text shown in the bottom-bar center area when no button is hovered.
    /// Hovering a button overrides this with the button's own label.
    void set_tooltip(std::string s) { tooltip_ = std::move(s); }

    // RE'd native canvas + bar geometry (toolbar-re.md Phase 2).
    static constexpr int kCanvasW    = 1024;
    // Columns of each bar's art that repeat on a wider canvas. The bottom
    // bar's lies in the dark centre recess (x 270..755).
    static constexpr Band kTopBarBand    = {430, 527};
    static constexpr Band kBottomBarBand = {598, 632};
    static constexpr int kTopBarH    = 20;
    static constexpr int kBottomBarH = 55;

private:
    struct Sprite {
        render::Texture tex;
        int w = 0;
        int h = 0;
        bool valid() const { return tex.valid(); }
    };

    struct ModeButton {
        std::string tag;        // 4-letter widget tag (also the click id)
        std::string sprite_id;  // manifest sprite id (note: worl→wmap)
        int x, y, w, h;         // rect in barb-local coords (widget = ½ sprite)
        bool right_group;       // pinned to the right edge on resize
        bool is_toggle;         // true = toggle group; false = stateless action
        const char* tooltip;    // bottom-bar center hint while hovered; an
                                // embedded '\n' splits it into the original's
                                // two-line (name / description) hot1+hot2 form
    };

    const Sprite* sprite(const std::string& id) const;

    // ── Top-bar speed/region dropdowns (dropdown-menus-re.md) ────────────────
    // The two controls are a display field (rout/butt.a6g) + an open-arrow
    // (stdc/down.a6g); clicking the arrow drops a panel (tool/regm.a6g frame)
    // of selectable rows (each row = stdc/sele.a6g highlight + font/sans/9).
    enum class Popup { None, Speed, Region };

    struct SpeedOption { const char* label; int code; };

    // PAUSE / ½ / 1 / 2 / 4 × with the RE'd speed codes (item+8 values).
    static const std::vector<SpeedOption>& speed_options();

    int  popup_item_count(Popup p) const;
    std::string popup_item_label(Popup p, int i) const;
    Rect popup_panel_rect(Popup p) const;   // regm frame, screen space
    Rect popup_list_rect(Popup p)  const;   // inner item area (panel-relative inset)
    Rect popup_item_rect(Popup p, int i) const;
    void render_popup(SDL_Renderer* r, FontCache& fonts, Popup p) const;

    // Top-bar dropdown-arrow rects (RE rects, anchored to the left edge).
    Rect speed_arrow_rect()   const { return {sx_left(146), top_y() + 1, 22, 18}; }
    Rect region_arrow_rect()  const { return {sx_left(429), top_y() + 1, 22, 18}; }

    // Canvas-x → screen-x, for left- and right-anchored widgets respectively.
    int sx_left(int cx)  const { return bounds_.x + cx; }
    int sx_right(int cx) const { return bounds_.x + bounds_.w - (kCanvasW - cx); }
    int sx_center(int cx) const { return bounds_.x + cx + (bounds_.w - kCanvasW) / 2; }
    int top_y()    const { return bounds_.y; }
    int bottom_y() const { return bounds_.y + bounds_.h - kBottomBarH; }

    Rect top_bar_rect()    const { return {bounds_.x, top_y(),    bounds_.w, kTopBarH}; }
    Rect bottom_bar_rect() const { return {bounds_.x, bottom_y(), bounds_.w, kBottomBarH}; }
    Rect button_rect(const ModeButton& b) const;

    void blit(SDL_Renderer* r, const Sprite& s, int frame, int frame_w,
              const Rect& dst) const;
    void draw_label(SDL_Renderer* r, FontCache& fonts, const std::string& text,
                    const Rect& box, SDL_Color color, bool center_h = false) const;

    std::map<std::string, Sprite> sprites_;
    std::vector<ModeButton>       buttons_;

    std::string active_mode_;   // "" = none active
    std::string view_ = "terr";
    bool button_hidden(const ModeButton& b) const { return b.tag == "cons" && view_ == "regi"; }

    int hovered_btn_ = -1;
    int pressed_btn_ = -1;

    // Dropdown state. The HUD owns only which popup is open and the hover
    // highlight; all game state changes go out through the callbacks.
    Popup open_popup_     = Popup::None;
    int   hovered_item_   = -1;
    std::vector<std::string> regions_;
    int   current_region_ = 0;

    std::string treasury_    = "0";
    std::string speed_       = "x1";
    std::string region_name_;
    std::string date_        = "1666 BC";
    std::string tooltip_;
};

}  // namespace opente::ui
