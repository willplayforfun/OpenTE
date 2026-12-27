#pragma once

// Runs the Merchants panel and draws nothing itself.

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

private:
    void refresh();
    void hire(int candidate);

    const data::DataRegistry* registry_;
    sim::GameSession* session_;
    render::SpriteCache* sprites_;
    ui::UIManager* ui_manager_;
    MessageStack* messages_;
    audio::AudioSystem* audio_;
    ui::MerchantPanel* panel_ = nullptr;  // owned by ui_manager_
};

}  // namespace opente::gameplay
