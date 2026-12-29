#pragma once

// A merchant's new ability as the player sees it: puts up the window when one is
// waiting for a choice and passes the choice on. sim/abilities.h has the rules.
// Everything passed to the constructor must outlive this.

#include <SDL.h>

#include <string>

#include "audio/audio_system.h"
#include "data/registry.h"
#include "render/sprite_cache.h"
#include "sim/game_session.h"
#include "ui/graduation_dialog.h"

namespace opente::gameplay {

class GraduationController {
public:
    GraduationController(const data::DataRegistry& registry, sim::GameSession& session,
                         render::SpriteCache& sprites, audio::AudioSystem& audio);

    /// While the window is open, the scene gives it every event.
    bool dialog_open() const { return dialog_.is_open(); }
    void handle_dialog_event(const SDL_Event& ui_event);
    /// The size of the UI canvas.
    void set_dialog_canvas(int width, int height) { dialog_.set_canvas(width, height); }
    void render_dialog(SDL_Renderer* renderer, render::FontCache& fonts) const {
        dialog_.render(renderer, fonts);
    }
    std::string hint() const { return dialog_.hint(); }

    /// Opens the window for a waiting choice. Call once a frame, when no other
    /// question is up.
    void update();

private:
    ui::GraduationDialog::Content describe(int merchant) const;

    const data::DataRegistry* registry_;
    sim::GameSession* session_;
    audio::AudioSystem* audio_;
    ui::GraduationDialog dialog_;
    int merchant_ = -1;  // whose choice is on screen
};

}  // namespace opente::gameplay
