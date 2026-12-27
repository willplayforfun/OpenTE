#pragma once

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "audio/audio_system.h"
#include "ui/panel.h"
#include "ui/scaling.h"
#include "ui/skin.h"
#include "ui/widget.h"

namespace opente::ui {

/// The build menu, down the left side of the terrain view:
///   - five category rows: pathways, markets, depots, production and demand
///     buildings;
///   - the category's scrollable list of buildings or path types;
///   - a picture, then the name, cost and description of the selected one;
///   - Confirm with the price, shown by set_confirm_visible(true), and Exit.
///
/// Text is drawn as it is written. The `seri` and `sans` faces have small
/// capitals for lowercase letters, so all-caps strings read as full capitals and
/// mixed-case ones as small capitals.

// --- Data types for caller-supplied tab content ------------------------------

struct BuildMenuEntry {
    std::string id;
    std::string label;
    std::string desc;
    int  cost       = 0;
    bool is_pathway = false;
};

struct BuildMenuData {
    static constexpr int kNumTabs = 5;
    std::vector<BuildMenuEntry> tabs[kNumTabs];
};

/// UI label strings for the panel, resolved from the extracted `strings` table
/// (`cons.labl.*`). The defaults are the same texts, so the menu
/// still renders correctly if the string table is unavailable. Some strings are
/// TEMPLATES carrying positional placeholders like `[1 cost]` / `[1 building]`,
/// which BuildMenu substitutes at render time with the live value.
struct BuildMenuStrings {
    std::string title = "C O N S T R U C T I O N";   // cons.labl.titl
    // Category labels, indexed to match the tab order: path, mark, depo, prod, dema.
    std::string categories[BuildMenuData::kNumTabs] = {
        "PATHWAYS", "MARKETS", "DEPOTS", "PRODUCTION BUILDINGS", "DEMAND BUILDINGS",
    };
    std::string confirm = "CONFIRM     ([1 cost] coins)";   // cons.labl.conf (template)
    std::string cancel  = "Exit construction mode";         // cons.labl.canc
    std::string row     = "[1 building]   [2 cost] coins";  // cons.labl.bnam (template)
};

// --- Widget ------------------------------------------------------------------

class BuildMenu : public Widget {
public:
    explicit BuildMenu(audio::AudioSystem& audio, ConsSkin skin = {});

    void layout(Rect window_bounds) override;
    void render(SDL_Renderer* renderer, FontCache& fonts) const override;
    bool handle_event(const SDL_Event& e) override;

    // Populate all 5 tabs from pre-built data (call after construction or
    // whenever the available-buildings set changes).
    void set_data(const BuildMenuData& data);

    // Set the panel's label strings (from the extracted `strings` table). If
    // never called, the BuildMenuStrings defaults apply.
    void set_strings(BuildMenuStrings strings);

    // Supply preview sprites for the four path types (keyed by path id:
    // "trai", "road", "rail", "cana"). Borrowed textures — the caller must
    // keep the underlying render::Texture alive for the widget's lifetime.
    void set_path_sprites(std::map<std::string, SkinSprite> sprites);

    // Show/grey the CONFIRM button. Pass true when a building is pinned.
    void set_confirm_visible(bool visible);

    /// Price shown on Confirm for a pathway (buildings use the entry's cost).
    void set_path_price(std::optional<int> price) { path_price_ = price; }

    // When true the EXIT button label/behaviour reflects "you are in
    // construction mode". (Currently cosmetic — always labelled EXIT.)
    void set_construction_mode_active(bool active);

    // Deselect the currently highlighted building row.
    void clear_selection();
    /// Keeps scrolling while an arrow or the track is held down.
    void update(float dt);

    // Callbacks — all optional; set by caller after constructing.
    std::function<void(const std::string& id)> on_item_selected;  // list row clicked
    std::function<void()>                      on_confirm_clicked;
    std::function<void()>                      on_exit_clicked;

    static constexpr int kFallbackWidth  = 306;
    static constexpr int kFallbackHeight = 696;

private:
    // ---------------------------------------------------------------------------
    // Category definitions
    // ---------------------------------------------------------------------------
    static constexpr int kNumTabs = 5;
    struct TabDef {
        const char* type_filter;
        const char* label;
    };
    static constexpr TabDef kTabs[kNumTabs] = {
        {"path", "PATHWAYS"},
        {"mark", "MARKETS"},
        {"depo", "DEPOTS"},
        {"prod", "PRODUCTION BUILDINGS"},
        {"dema", "DEMAND BUILDINGS"},
    };

    // ---------------------------------------------------------------------------
    // Geometry, relative to the menu's top-left corner (the background sprite's).
    // ---------------------------------------------------------------------------
    static constexpr int kTitleX = -4, kTitleY = 15, kTitleW = 277, kTitleH = 25;

    // Five category rows, stacked, x=14 w=240 h=20. y per row below.
    // kCatY index order matches kTabs: {path, mark, depo, prod, dema}.
    static constexpr int kCatX = 14, kCatW = 240, kCatH = 20;
    static constexpr int kCatY[kNumTabs] = {66, 88, 110, 132, 154};

    // Building list, preview panel, description box.
    static constexpr int kListX = 38,  kListY = 186, kListW = 255, kListH = 121;
    static constexpr int kPrevX = 0,   kPrevY = 316, kPrevW = 272, kPrevH = 116;
    static constexpr int kDLblX = 22,  kDLblY = 461, kDLblW = 225, kDLblH = 20;
    static constexpr int kDescX = 22,  kDescY = 486, kDescW = 272, kDescH = 109;
    // The text wraps at this width, narrower than its box.
    static constexpr int kDescContentW = 225;

    // Bottom buttons: small icon (x=22) + wide label strip (x=61, w=204).
    // We make the whole icon+label strip clickable.
    static constexpr int kBtnX = 22, kBtnW = 243, kBtnH = 29;
    static constexpr int kConfY = 618;
    static constexpr int kCancY = 650;

    // Rows of cons.back, inside the list, that repeat on a taller canvas
    // (ui/scaling.h). The list grows by the added height and everything below
    // it moves down.
    static constexpr Band kStretchBand = {196, 304};

    // Building-list rows, the size of their highlight sprite (stdc.sele), flush
    // with the list's left edge.
    static constexpr int kRowWidth   = 194;
    static constexpr int kRowHeight  = 17;
    static constexpr int kScrollStep = kRowHeight * 2;

    // The scrollbar sprite sheet. Its arrows are A = (sprite_h - 16) / 4 tall:
    // 26 for the 16x120 sheet. The bar column width
    // is W = sprite_w = 16. Every region below is W wide, srcX = 0, and the
    // eight regions partition the 120px sheet exactly (26+26+4+4+4+4+26+26):
    //     up arrow     srcY 0        h A   (pressed: srcY A)
    //     thumb top    srcY 2A       h 4
    //     thumb middle srcY 2A+4     h 4   (tiled)
    //     thumb bottom srcY 2A+8     h 4
    //     track groove srcY 2A+12    h 4   (tiled; page-up + page-down regions)
    //     down arrow   srcY 2A+16    h A   (pressed: srcY 3A+16)
    // arrow_extent() recomputes A from the loaded sprite so the rects stay
    // correct even if the sheet is ever a different height.
    static constexpr int kScrollW        = 16;   // W (vscr column width)
    static constexpr int kThumbMinH      = 8;
    static constexpr int kSliceH         = 4;
    static constexpr int kArrowFallbackH = 16;   // no-skin fallback only

    // ---------------------------------------------------------------------------
    // State
    // ---------------------------------------------------------------------------
    ConsSkin skin_;
    BuildMenuStrings text_;
    std::map<std::string, SkinSprite> path_sprites_;  // keyed by "trai"/"road"/"rail"/"cana"

    std::vector<BuildMenuEntry> tab_entries_[kNumTabs];

    std::optional<int> path_price_;
    bool confirm_visible_          = false;
    bool construction_mode_active_ = false;

    int         active_tab_    = 1;  // default to MARKETS (index 1)
    std::string selected_id_;
    int         selected_row_  = -1;
    int         hover_row_     = -1;
    int         scroll_offset_ = 0;
    int         pressed_btn_   = 0;  // 0=none, 1=confirm, 2=cancel (held down)
    int         pressed_tab_   = -1; // tab or row held down, for its release sound
    int         pressed_row_   = -1;
    audio::AudioSystem* audio_;
    int         pressed_arrow_ = 0;  // 0=none, 1=up, 2=down (scrollbar arrow held)
    bool        dragging_thumb_ = false;
    int         held_page_     = 0;  // -1/+1 while the track is held above/below the thumb
    float       repeat_wait_   = 0;  // seconds to the next step of a held scroll
    int         mouse_x_ = 0, mouse_y_ = 0;
    int         drag_dy_       = 0;

    // ---------------------------------------------------------------------------
    // Laid-out geometry (set by layout())
    // ---------------------------------------------------------------------------
    Rect menu_rect_;
    Rect tab_rects_[kNumTabs] = {};
    Rect list_rect_;
    Rect preview_rect_;
    Rect info_rect_;
    Rect conf_rect_;
    Rect canc_rect_;
    int  dialog_ox_ = 0, dialog_oy_ = 0;
    int  extra_h_   = 0;  // canvas height beyond kBaseH

    std::unique_ptr<Panel> bg_panel_;

    // ---------------------------------------------------------------------------
    // Helpers
    // ---------------------------------------------------------------------------
    const std::vector<BuildMenuEntry>& active_entries() const noexcept {
        return tab_entries_[active_tab_];
    }
    const BuildMenuEntry* selected_entry() const noexcept;
    int  max_scroll() const noexcept;
    void clamp_scroll();
    int  row_screen_y(int i) const noexcept;
    void switch_tab(int tab);

    // Arrow button height, (sheet height - 16) / 4.
    // 26 for the stock 120px sheet; kArrowFallbackH when no skin is loaded.
    int  arrow_extent() const noexcept;

    bool scrollbar_geom(Rect& up, Rect& down, Rect& track, Rect& thumb) const;

    void render_scrollbar(SDL_Renderer* r) const;
    void render_list(SDL_Renderer* r, Font* font) const;
    void render_preview(SDL_Renderer* r) const;
    void render_info(SDL_Renderer* r, Font* name_font, Font* body_font) const;
    void render_bottom_buttons(SDL_Renderer* r, Font* font) const;

    static void blit_skin(SDL_Renderer* r, const SkinSprite& s, int ox, int oy,
                          int frame = 0, int nframes = 1);
};

}  // namespace opente::ui
