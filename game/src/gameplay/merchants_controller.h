#pragma once

// Runs the Merchants panel and draws nothing itself.

#include <functional>
#include <string>

#include "audio/audio_system.h"
#include "core/settings.h"
#include "data/registry.h"
#include "gameplay/message_stack.h"
#include "gameplay/side_panel.h"
#include "render/sprite_cache.h"
#include "ui/manager.h"
#include "ui/merchant_panel.h"

namespace opente::sim { class GameSession; }

namespace opente::gameplay {

/// How an ability is shown: its picture, name and description.
ui::AbilityEntry ability_entry(const data::DataRegistry& registry, int index);

class MerchantsController : public SidePanel {
public:
    MerchantsController(const data::DataRegistry& registry, sim::GameSession& session,
                        render::SpriteCache& sprites, ui::UIManager& ui_manager,
                        MessageStack& messages, audio::AudioSystem& audio,
                        const core::UserSettings& settings);

    void open_panel(int canvas_w, int canvas_h) override;
    void close_panel() override;
    bool panel_open() const override { return panel_ != nullptr; }
    int panel_right() const override;
    std::string hint(int x, int y) const override;
    /// Call once a frame.
    void update(float dt);

    /// Scrolls the map to a tile of a region.
    std::function<void(int region, int tx, int ty)> on_center;
    /// Opens the route editor, on a route if one is named.
    std::function<void(const std::string& route)> on_edit_route;

private:
    void refresh();
    void hire(int candidate);
    void center(int merchant);
    void center_destination(int merchant);
    void embark(int merchant, const std::string& route);
    ui::RosterRow roster_row(int index) const;

    const data::DataRegistry* registry_;
    sim::GameSession* session_;
    render::SpriteCache* sprites_;
    ui::UIManager* ui_manager_;
    MessageStack* messages_;
    audio::AudioSystem* audio_;
    const core::UserSettings* settings_;
    ui::MerchantPanel* panel_ = nullptr;  // owned by ui_manager_
    int last_selected_ = -1;              // the roster line picked when last closed
};

}  // namespace opente::gameplay
