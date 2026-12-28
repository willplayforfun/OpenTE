#pragma once

#include <SDL.h>

#include <functional>
#include <vector>

#include "data/registry.h"
#include "gameplay/signpost_window.h"
#include "render/sprite_cache.h"
#include "ui/manager.h"
#include "world/world.h"

namespace opente::gameplay {

/// The open signpost windows, at most one per signpost.
class SignpostWindows {
public:
    SignpostWindows(const data::DataRegistry& registry, const world::World& world,
                    render::SpriteCache& sprites, ui::UIManager& ui_manager,
                    audio::AudioSystem& audio)
        : registry_(&registry), world_(&world), sprites_(&sprites), ui_manager_(&ui_manager),
          audio_(&audio) {}

    /// Called when the player asks to go to a signpost's counterpart, with the
    /// region it is in and its tile.
    std::function<void(int region, int tx, int ty)> on_travel;

    /// Opens the window of the signpost on a tile of `region`, centred on
    /// `anchor` on the UI canvas. Returns false if there is no signpost there;
    /// true if its window was open already.
    bool open(const world::Region& region, int tx, int ty, SDL_Point anchor, SDL_Point canvas);
    /// Carries out what the windows' buttons asked for. Call once a frame.
    void update();
    /// Closes the most recently opened one; false if there is none.
    bool close_top();
    void close_all();
    /// Whether a window is over a point of the UI canvas.
    bool covers(int x, int y) const;

private:
    const data::DataRegistry* registry_;
    const world::World* world_;
    render::SpriteCache* sprites_;
    ui::UIManager* ui_manager_;
    audio::AudioSystem* audio_;
    std::vector<SignpostWindow*> windows_;  // owned by ui_manager_
};

}  // namespace opente::gameplay
