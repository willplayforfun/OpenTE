#pragma once

// A column of settings, as the options screens show them: headings, tick boxes,
// values stepped up and down and choices side by side. Also the framed panel
// they sit on.

#include <SDL.h>

#include <functional>
#include <string>
#include <vector>

#include "audio/audio_system.h"
#include "render/font_cache.h"
#include "render/texture.h"
#include "ui/button_press.h"
#include "ui/hold_repeat.h"
#include "ui/widget.h"

namespace opente::ui {

/// One line of an `OptionList`. It reads and writes the setting it points at,
/// which must outlive the list.
struct OptionRow {
    enum class Kind { Heading, Note, Toggle, Stepper, Choice };
    static constexpr int kMaxChoices = 8;

    Kind kind = Kind::Heading;
    std::string label;
    bool enabled = true;  // a row that is not is greyed and cannot be changed

    bool* flag = nullptr;  // of a toggle
    bool inverted = false;  // ticked when the flag is false

    int* value = nullptr;  // of a stepper or a choice
    int min = 0, max = 0, step = 1;
    std::function<std::string(int)> show;  // how the value reads; as a number if empty
    std::vector<std::string> choices;      // of a choice: what `min` and up are called

    static OptionRow heading(std::string label) { return {Kind::Heading, std::move(label)}; }
    static OptionRow note(std::string label) { return {Kind::Note, std::move(label)}; }
    static OptionRow toggle(std::string label, bool& flag, bool inverted = false) {
        OptionRow row{Kind::Toggle, std::move(label)};
        row.flag = &flag;
        row.inverted = inverted;
        return row;
    }
    static OptionRow stepper(std::string label, int& value, int min, int max, int step,
                             std::function<std::string(int)> show = {}) {
        OptionRow row{Kind::Stepper, std::move(label)};
        row.value = &value;
        row.min = min;
        row.max = max;
        row.step = step;
        row.show = std::move(show);
        return row;
    }
    /// All of the choices shown in a row; the value is `first` for the first of
    /// them, and counts up. At most `kMaxChoices`.
    static OptionRow choice(std::string label, int& value, int first,
                            std::vector<std::string> choices) {
        OptionRow row{Kind::Choice, std::move(label)};
        row.value = &value;
        row.min = first;
        row.choices = std::move(choices);
        return row;
    }
};

/// The stone panel, stretched to `box` by repeating its middle.
void draw_stone_panel(SDL_Renderer* renderer, const render::Texture& stone, const Rect& box);

/// A button that is only its words: gold, white under the mouse, and shifted a
/// pixel while pressed.
void draw_text_button(SDL_Renderer* renderer, render::BitmapFont* font, const std::string& label,
                      const Rect& box, bool centre, bool hovered, bool pressed);

class OptionList {
public:
    /// Lays the rows out from the top of `area`.
    void set_rows(std::vector<OptionRow> rows, const Rect& area, render::FontCache& fonts);
    void clear() { set_rows_empty(); }

    /// Whether the event changed a setting.
    bool handle_event(const SDL_Event& event, audio::AudioSystem& audio);
    /// Steps a held value on. Whether it did. Call once a frame.
    bool update(float dt, audio::AudioSystem& audio);
    void render(SDL_Renderer* renderer, render::FontCache& fonts) const;

private:
    static constexpr int kNone = -1;
    /// What of a row is under the mouse; a choice's boxes count up from
    /// `kFirstChoice`.
    enum Part { kToggle, kLess, kMore, kFirstChoice,
                kParts = kFirstChoice + OptionRow::kMaxChoices };

    struct Line {
        OptionRow row;
        Rect box;
        std::vector<std::string> text;  // the label, wrapped
    };

    static Rect less_box(const Line& line);
    static Rect more_box(const Line& line);
    static Rect choice_box(const Line& line, int choice);
    int hit(int x, int y) const;
    /// Acts on a clicked part. Whether a setting changed.
    bool activate(int id);
    void set_rows_empty();

    std::vector<Line> lines_;
    ButtonPress<int, kNone> press_;
    HoldRepeat repeat_;
    int held_ = kNone;  // the stepper button being held
    int hovered_ = kNone;
};

}  // namespace opente::ui
