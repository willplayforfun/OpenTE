#pragma once

#include <SDL.h>

#include <string>
#include <vector>

#include "gameplay/market_window.h"
#include "gameplay/message_stack.h"
#include "ui/manager.h"

namespace opente::gameplay {

/// The open market windows, at most one per market.
class MarketWindows {
public:
    MarketWindows(const data::DataRegistry& registry, sim::GameSession& session,
                  render::SpriteCache& sprites, ui::UIManager& ui_manager,
                  MessageStack& messages, audio::AudioSystem& audio)
        : registry_(&registry), session_(&session), sprites_(&sprites),
          ui_manager_(&ui_manager), messages_(&messages), audio_(&audio) {}

    /// Opens the window of the market standing on a tile of a region, centred
    /// on `anchor` on the UI canvas. Returns false if there is no market there;
    /// true if its window was open already.
    bool open(int region, int tx, int ty, SDL_Point anchor, SDL_Point canvas);
    /// Carries out what the windows' buttons asked for. Call once a frame.
    void update(float dt);
    /// Closes the most recently opened one; false if there is none.
    bool close_top();
    void close_all();
    const std::vector<MarketWindow*>& windows() const { return windows_; }
    /// The hint of the newest window that has one at a point, "" if none does.
    std::string hint(int x, int y) const;
    /// Whether a point is on any of the windows.
    bool covers(int x, int y) const;

private:
    const data::DataRegistry* registry_;
    sim::GameSession* session_;
    render::SpriteCache* sprites_;
    ui::UIManager* ui_manager_;
    MessageStack* messages_;
    audio::AudioSystem* audio_;
    std::vector<MarketWindow*> windows_;  // owned by ui_manager_
};

}  // namespace opente::gameplay
