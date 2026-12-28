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
#include "ui/hold_repeat.h"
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
    struct Hit {
        Part part = Part::None;
        int index = 0;
        bool operator==(const Hit&) const = default;
    };
    enum class Question { Overwrite, Delete, Failure };
    enum class Align { Left, Centre, Right };

    bool saving() const { return mode_ == Mode::Save; }
    Rect list_box() const;
    Rect box_of(Part part) const;
    int rows() const;  // how many are in sight
    /// Whether a button or arrow is there to be pressed.
    bool shown(Part part) const;
    Hit hit(int x, int y) const;

    void refresh();
    void scroll(int by);
    void activate(Hit target);
    void type(const SDL_Event& event);
    void ask(Question question, const std::string& title, const std::string& body);

    void render_list();
    void render_name_field();
    void render_button(const std::string& label, Part part, Align align);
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
    int first_row_ = 0;
    int selected_ = -1;
    std::string name_;  // in the name field

    Hit hovered_;
    Hit pressed_;
    HoldRepeat repeat_;

    bool wants_close_ = false;
    std::optional<std::string> save_;
    std::optional<std::string> load_;
};

}  // namespace opente::ui
