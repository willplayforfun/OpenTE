#pragma once

// Encounters as the player sees them: puts up the window when bandits are met,
// passes on the choice made and tells what came of it. sim/combat.h has the
// rules. Everything passed to the constructor must outlive this.

#include <SDL.h>

#include <string>
#include <vector>

#include "audio/audio_system.h"
#include "data/registry.h"
#include "gameplay/popup.h"
#include "render/sprite_cache.h"
#include "sim/game_session.h"
#include "ui/combat_dialog.h"

namespace opente::gameplay {

class CombatController : public Popup {
public:
    CombatController(const data::DataRegistry& registry, sim::GameSession& session,
                     render::SpriteCache& sprites, audio::AudioSystem& audio);

    bool dialog_open() const override { return dialog_.is_open(); }
    void handle_dialog_event(const SDL_Event& ui_event) override;
    void set_dialog_canvas(int width, int height) override { dialog_.set_canvas(width, height); }
    void render_dialog(SDL_Renderer* renderer, render::FontCache& fonts) const override {
        dialog_.render(renderer, fonts);
    }
    void open_if_waiting() override;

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
