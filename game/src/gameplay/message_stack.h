#pragma once

#include <SDL.h>

#include <string>
#include <vector>

#include "audio/audio_system.h"
#include "data/registry.h"
#include "render/font_cache.h"
#include "render/sprite_cache.h"

namespace opente::gameplay {

/// Messages to the player, stacked under the top bar. Each has an icon that
/// dismisses it when clicked, and disappears by itself after a while.
class MessageStack {
public:
    MessageStack(const data::DataRegistry& registry, render::SpriteCache& sprites,
                 audio::AudioSystem& audio)
        : registry_(&registry), sprites_(&sprites), audio_(&audio) {}

    /// Adds the `uist.mess.<code>` text. `icon` is a `ui.d_ui.bcmi` sprite.
    void show(const std::string& code, const std::string& icon = "uerr");
    /// As `show`, with the text already put together.
    void show_text(const std::string& text, const std::string& icon);
    /// News of an event, under its own icon (a whole sprite id) and sound.
    void show_event(const std::string& text, const std::string& sprite);
    void update(float dt);

    /// `left` and `right` are the edges of the free part of the UI canvas.
    void render(SDL_Renderer* renderer, render::FontCache& fonts, int left, int right) const;
    /// Dismisses the message whose icon is at (x, y), or every message if Shift
    /// is held. Returns false if there is no icon there.
    bool click(render::FontCache& fonts, int left, int right, int x, int y);

private:
    struct Message {
        std::string text;
        std::string icon;  // a sprite id
        float seconds_left;
    };
    /// Where a message is drawn, in the order of `messages_`.
    struct Layout {
        int y = 0;
        std::vector<std::string> lines;
    };
    std::vector<Layout> layout(const render::BitmapFont& font, int left, int right) const;

    const data::DataRegistry* registry_;
    render::SpriteCache* sprites_;
    audio::AudioSystem* audio_;
    std::vector<Message> messages_;
};

}  // namespace opente::gameplay
