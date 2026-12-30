#pragma once

#include <SDL.h>

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "audio/audio_system.h"
#include "core/save_store.h"
#include "core/scene.h"
#include "data/registry.h"
#include "input/key_bindings.h"
#include "render/font_cache.h"
#include "render/sprite_cache.h"
#include "ui/confirm_dialog.h"
#include "ui/menu_mouse.h"
#include "ui/menu_widgets.h"
#include "ui/scroll_list.h"
#include "ui/widget.h"

namespace opente::ui {

/// The Save Game and Load Game screens: the list of saves, with a name field to
/// save under or a button to delete.
///
/// The scene asks and lists; the caller does the saving and loading, checking
/// between frames for:
///   wants_close()  → return to the main menu
///   take_save()    → save the game under this name
///   take_load()    → load the save with this key
/// and calls report_failure() if that did not work.
class SaveScene : public core::Scene {
public:
    enum class Mode { Save, Load };

    SaveScene(SDL_Renderer* renderer, const data::DataRegistry& registry,
              audio::AudioSystem& audio, const input::KeyBindings& keys,
              core::SaveLibrary& saves, Mode mode);
    ~SaveScene() override;

    bool handle_event(const SDL_Event& event) override;
    void update(float dt) override;
    void render() override;

    bool wants_close() const { return wants_close_; }
    std::optional<std::string> take_save() { return std::exchange(save_, std::nullopt); }
    std::optional<std::string> take_load() { return std::exchange(load_, std::nullopt); }
    void report_failure(const std::string& title, const std::string& message);

private:
    enum class Part { None, Row, Up, Down, Accept, Cancel, Delete };
    using Hit = MenuHit<Part>;
    enum class Question { Overwrite, Delete, Failure };

    bool saving() const { return mode_ == Mode::Save; }
    Rect box_of(Part button) const;
    /// Whether a button is there to be pressed.
    bool shown(Part button) const;
    Hit hit(int x, int y) const;
    /// The selected save, or null.
    const core::SaveLibrary::Entry* selected() const;

    void refresh();
    void activate(Hit target);
    /// What a click does: two on the selected save are the same as Load Game.
    void click(const Hit& target, int clicks);
    void type(const SDL_Event& event);
    void ask(Question question, const std::string& title, const std::string& body);

    void render_list();
    void render_name_field();
    void render_button(const std::string& label, Part part, TextAlign align);
    std::string description(const core::SaveLibrary::Entry& entry) const;

    SDL_Renderer* renderer_;
    const data::DataRegistry* registry_;
    audio::AudioSystem* audio_;
    const input::KeyBindings* keys_;
    core::SaveLibrary* saves_;
    Mode mode_;

    render::SpriteCache sprites_;
    render::FontCache fonts_;
    ConfirmDialog confirm_;
    Question question_ = Question::Failure;

    std::vector<core::SaveLibrary::Entry> entries_;
    ScrollList list_;
    std::string name_;  // in the name field

    MenuMouse<Part> mouse_;

    bool wants_close_ = false;
    std::optional<std::string> save_;
    std::optional<std::string> load_;
};

}  // namespace opente::ui
