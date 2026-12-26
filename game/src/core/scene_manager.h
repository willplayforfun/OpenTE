#pragma once

#include <SDL.h>

#include "core/scene.h"

namespace opente::core {

/// Routes the main loop to the current scene. App owns the scenes, so that
/// one can stay alive while another is shown.
class SceneManager {
public:
    void set_scene(Scene* scene) { scene_ = scene; }

    bool has_scene() const { return scene_ != nullptr; }

    bool handle_event(const SDL_Event& event);
    void update(float dt);
    void render();
    bool wants_quit() const;

private:
    Scene* scene_ = nullptr;
};

}  // namespace opente::core
