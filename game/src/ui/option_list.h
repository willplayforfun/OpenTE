#pragma once

// A column of settings, as the options screens show them: headings, tick boxes,
// values stepped up and down and choices side by side.

#include <SDL.h>

#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "audio/audio_system.h"
#include "render/font_cache.h"
#include "ui/button_press.h"
#include "ui/hold_repeat.h"
#include "ui/widget.h"

namespace opente::ui {

/// One line of an `OptionList`. It reads and writes the setting it points at,
/// which must outlive the list.
struct OptionRow {
    enum class Kind { Heading, Note, Toggle, Stepper, Choice, Button };

    Kind kind = Kind::Heading;
    std::string label;
    bool enabled = true;  // a row that is not is greyed and cannot be changed

    bool* flag = nullptr;  // of a toggle, or set when a button is clicked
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
    static OptionRow button(std::string label, bool& pressed) {
        OptionRow row{Kind::Button, std::move(label)};
        row.flag = &pressed;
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
    /// them, and counts up.
    static OptionRow choice(std::string label, int& value, int first,
                            std::vector<std::string> choices) {
        OptionRow row{Kind::Choice, std::move(label)};
        row.value = &value;
        row.min = first;
        row.choices = std::move(choices);
        return row;
    }
};

/// What of which row of an `OptionList` is at a point.
struct OptionHit {
    enum class Part { None, Toggle, Less, More, Choice, Button };

    Part part = Part::None;
    int row = 0;
    int choice = 0;  // which box of a choice

    bool operator==(const OptionHit&) const = default;
    bool stepper() const { return part == Part::Less || part == Part::More; }
};

class OptionList {
public:
    /// Lays the rows out from the top of `area`.
    void set_rows(std::vector<OptionRow> rows, const Rect& area, render::FontCache& fonts);
    void clear();

    /// Whether the event changed a setting.
    bool handle_event(const SDL_Event& event, audio::AudioSystem& audio);
    /// Steps a held value on. Whether it did. Call once a frame.
    bool update(float dt, audio::AudioSystem& audio);
    void render(SDL_Renderer* renderer, render::FontCache& fonts) const;

private:
    struct Line {
        OptionRow row;
        Rect box;
        std::vector<std::string> text;  // the label, wrapped
        int choice_w = 0;               // of each box of a choice
    };

    static Rect less_box(const Line& line);
    static Rect more_box(const Line& line);
    static Rect choice_box(const Line& line, int choice);
    OptionHit hit(int x, int y) const;
    /// Acts on a clicked part. Whether a setting changed.
    bool activate(const OptionHit& target);

    std::vector<Line> lines_;
    ButtonPress<OptionHit, OptionHit{}> press_;
    HoldRepeat repeat_;
    OptionHit held_;  // the stepper button being held
    OptionHit hovered_;
};

}  // namespace opente::ui
