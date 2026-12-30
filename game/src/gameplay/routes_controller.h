#pragma once

// Runs the route editor: holds the route being written, answers its clicks and
// asks before anything unsaved is thrown away.

#include <functional>
#include <string>

#include "audio/audio_system.h"
#include "core/settings.h"
#include "data/registry.h"
#include "gameplay/message_stack.h"
#include "gameplay/popup.h"
#include "gameplay/side_panel.h"
#include "gameplay/tips.h"
#include "input/key_bindings.h"
#include "render/sprite_cache.h"
#include "sim/route.h"
#include "ui/confirm_dialog.h"
#include "ui/manager.h"
#include "ui/route_panel.h"

namespace opente::sim { class GameSession; }

namespace opente::gameplay {

class RoutesController : public SidePanel, public Popup {
public:
    RoutesController(SDL_Renderer* renderer, const data::DataRegistry& registry,
                     sim::GameSession& session, render::SpriteCache& sprites,
                     ui::UIManager& ui_manager, MessageStack& messages,
                     audio::AudioSystem& audio, const input::KeyBindings& keys, Tips& tips,
                     const core::UserSettings& settings);

    void open_panel(int canvas_w, int canvas_h) override;
    /// Keeps the route being written, to be taken up again.
    void close_panel() override;
    bool panel_open() const override { return panel_ != nullptr; }
    int panel_right() const override;
    std::string hint(int x, int y) const override;
    /// Opens a saved route in the open panel.
    void edit(const std::string& route);
    /// Call once a frame.
    void update(float dt);
    /// Whether the route's name is being typed.
    bool typing() const { return panel_ && panel_->typing(); }

    bool dialog_open() const override { return dialog_.is_open(); }
    void handle_dialog_event(const SDL_Event& ui_event) override;
    void render_dialog(SDL_Renderer* renderer, render::FontCache& fonts) const override {
        dialog_.render(renderer, fonts);
    }
    bool shows_paused() const override { return false; }

    /// Scrolls the map to a tile of a region.
    std::function<void(int region, int tx, int ty)> on_center;
    /// Closes the panel once a route is saved.
    std::function<void()> on_saved;

private:
    void refresh();
    ui::RouteView view() const;
    bool unsaved() const;
    /// Runs `action`, after asking if there is unsaved work to lose.
    void leave_route(std::function<void()> action);
    void ask(const std::string& title, const std::string& body, std::function<void()> action);
    void start_new();
    void load(const std::string& name);
    void say(const std::string& key, const std::string& icon,
             const std::string& token = {}, const std::string& value = {});

    void add_stop();
    void market_menu(int stop);
    void transporter_menu(int stop);
    void guard_menu(int stop, int slot, bool shift_click);
    /// Gives a stop a transporter it can depart on, if it has none.
    void settle_transporter(int stop);
    void change_cargo(int stop, const std::string& good, bool add);
    void save();
    void remove_route();

    const data::DataRegistry* registry_;
    sim::GameSession* session_;
    render::SpriteCache* sprites_;
    ui::UIManager* ui_manager_;
    MessageStack* messages_;
    audio::AudioSystem* audio_;
    Tips* tips_;
    const core::UserSettings* settings_;
    ui::ConfirmDialog dialog_;
    std::function<void()> confirmed_;
    ui::RoutePanel* panel_ = nullptr;  // owned by ui_manager_

    sim::Route draft_;
    std::string saved_name_;  // of the saved route being edited; empty if new
    int selected_ = 0;        // the stop whose market is shown
    bool folded_ = false;     // every stop cut down to its market and goods
};

}  // namespace opente::gameplay
