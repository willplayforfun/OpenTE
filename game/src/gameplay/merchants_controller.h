#pragma once

// Runs the Merchants panel and draws nothing itself.

#include <functional>
#include <string>

#include "audio/audio_system.h"
#include "data/registry.h"
#include "gameplay/message_stack.h"
#include "render/sprite_cache.h"
#include "ui/manager.h"
#include "ui/merchant_panel.h"

namespace opente::sim { class GameSession; }

namespace opente::gameplay {

class MerchantsController {
public:
    MerchantsController(const data::DataRegistry& registry, sim::GameSession& session,
                        render::SpriteCache& sprites, ui::UIManager& ui_manager,
                        MessageStack& messages, audio::AudioSystem& audio);

    void open_panel(int canvas_w, int canvas_h);
    void close_panel();
    bool panel_open() const { return panel_ != nullptr; }
    /// The right edge of the panel, 0 if it is closed.
    int panel_right() const;
    /// The panel's status bar text for a screen point; empty if it has none.
    std::string hint(int x, int y) const;
    /// Call once a frame.
    void update(float dt);

    /// Scrolls the map to a tile of a region.
    std::function<void(int region, int tx, int ty)> on_center;

private:
    void refresh();
    void hire(int candidate);
    void center(int merchant);

    const data::DataRegistry* registry_;
    sim::GameSession* session_;
    render::SpriteCache* sprites_;
    ui::UIManager* ui_manager_;
    MessageStack* messages_;
    audio::AudioSystem* audio_;
    ui::MerchantPanel* panel_ = nullptr;  // owned by ui_manager_
};

}  // namespace opente::gameplay
