#pragma once

// Encounters as the player sees them: puts up the window when bandits are met,
// passes on the choice made and tells what came of it. sim/combat.h has the
// rules. Everything passed to the constructor must outlive this.

#include <SDL.h>

#include <string>
#include <vector>

#include "audio/audio_system.h"
#include "data/registry.h"
#include "render/sprite_cache.h"
#include "sim/game_session.h"
#include "ui/combat_dialog.h"

namespace opente::gameplay {

class CombatController {
public:
    CombatController(const data::DataRegistry& registry, sim::GameSession& session,
                     render::SpriteCache& sprites, audio::AudioSystem& audio);

    /// While the window is open, the scene gives it every event.
    bool dialog_open() const { return dialog_.is_open(); }
    void handle_dialog_event(const SDL_Event& ui_event);
    /// The size of the UI canvas, which the window is centred on.
    void set_dialog_canvas(int width, int height) { dialog_.set_canvas(width, height); }
    void render_dialog(SDL_Renderer* renderer, render::FontCache& fonts) const {
        dialog_.render(renderer, fonts);
    }

    /// Opens the window for a pending encounter. Call once a frame, when no
    /// other question is up.
    void update();

private:
    ui::CombatDialog::Content describe(const sim::EncounterView& view) const;
    std::string result_text(const sim::CombatReport& report) const;

    const data::DataRegistry* registry_;
    sim::GameSession* session_;
    render::SpriteCache* sprites_;
    audio::AudioSystem* audio_;
    ui::CombatDialog dialog_;
};

}  // namespace opente::gameplay
