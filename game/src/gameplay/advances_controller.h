#pragma once

// Advances as the player sees them: the panel, the pop-up for one newly on sale
// and the messages about the rest. sim/advances.h holds the rules. Everything
// passed to the constructor must outlive this.

#include <SDL.h>

#include <deque>
#include <string>

#include "audio/audio_system.h"
#include "data/registry.h"
#include "gameplay/message_stack.h"
#include "gameplay/side_panel.h"
#include "render/sprite_cache.h"
#include "ui/advance_dialog.h"
#include "ui/advances_panel.h"
#include "ui/manager.h"

namespace opente::sim { class GameSession; }

namespace opente::gameplay {

class AdvancesController : public SidePanel {
public:
    AdvancesController(const data::DataRegistry& registry, sim::GameSession& session,
                       render::SpriteCache& sprites, ui::UIManager& ui_manager,
                       MessageStack& messages, audio::AudioSystem& audio);

    // The panel holds callbacks to this object.
    AdvancesController(const AdvancesController&) = delete;
    AdvancesController& operator=(const AdvancesController&) = delete;

    void open_panel(int canvas_w, int canvas_h) override;
    void close_panel() override;
    bool panel_open() const override { return panel_ != nullptr; }
    int panel_right() const override;

    /// The region whose culture names the buildings in descriptions.
    void set_region(int region_index);

    /// While the pop-up is open, the scene gives it every event.
    bool dialog_open() const { return dialog_.is_open(); }
    void handle_dialog_event(const SDL_Event& ui_event);
    /// The size of the UI canvas, which the pop-up is centred on.
    void set_dialog_canvas(int width, int height) { dialog_.set_canvas(width, height); }
    /// Shows the pop-up for any advance to try it out: neither button does
    /// anything but close it. Ignored while a pop-up is open.
    void preview_dialog(const std::string& id);
    void render_dialog(SDL_Renderer* renderer, render::FontCache& fonts) const {
        dialog_.render(renderer, fonts);
    }

    /// Passes on what has happened to advances and keeps the panel current.
    /// Call once a frame.
    void update(float dt);

private:
    /// What the advance brings, one kind to a line.
    std::string summary(const std::string& id) const;
    ui::AdvanceDetail describe(const std::string& id) const;
    std::string name_and_price(const std::string& id, const char* key,
                               const char* fallback) const;
    void refresh();
    void purchase(const std::string& id);
    void ask_next();
    void show_dialog(const std::string& id);
    void announce(const std::string& id);

    const data::DataRegistry* registry_;
    sim::GameSession* session_;
    render::SpriteCache* sprites_;
    ui::UIManager* ui_manager_;
    MessageStack* messages_;
    audio::AudioSystem* audio_;
    int region_index_ = 0;

    ui::AdvancesPanel* panel_ = nullptr;  // owned by ui_manager_
    unsigned shown_revision_ = 0;
    int shown_money_ = 0;
    ui::AdvanceDialog dialog_;
    std::deque<std::string> to_ask_;  // newly on sale
    std::string asking_;
    bool previewing_ = false;
};

}  // namespace opente::gameplay
