#pragma once

// A column of settings, as the options screens show them: headings, tick boxes
// and values stepped up and down. Also the framed panel they sit on.

#include <SDL.h>

#include <functional>
#include <string>
#include <vector>

#include "audio/audio_system.h"
#include "data/registry.h"
#include "render/font_cache.h"
#include "render/texture.h"
#include "ui/button_press.h"
#include "ui/hold_repeat.h"
#include "ui/widget.h"

namespace opente::ui {

/// One line of an `OptionList`. It reads and writes the setting it points at,
/// which must outlive the list.
struct OptionRow {
    enum class Kind { Heading, Note, Toggle, Stepper };

    Kind kind = Kind::Heading;
    std::string label;
    bool enabled = true;  // a row that is not is greyed and cannot be changed

    bool* flag = nullptr;  // of a toggle
    bool inverted = false;  // ticked when the flag is false

    int* value = nullptr;  // of a stepper
    int min = 0, max = 0, step = 1;
    std::function<std::string(int)> show;  // how the value reads; as a number if empty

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
};

/// The stone panel, stretched to `box` by repeating its middle.
void draw_stone_panel(SDL_Renderer* renderer, const render::Texture& stone, const Rect& box);

/// A button that is only its words: gold, white under the mouse, and shifted a
/// pixel while pressed.
void draw_text_button(SDL_Renderer* renderer, render::BitmapFont* font, const std::string& label,
                      const Rect& box, bool centre, bool hovered, bool pressed);

class OptionList {
public:
    void init(SDL_Renderer* renderer, const data::DataRegistry& registry);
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
    enum Part { kToggle, kLess, kMore, kParts };

    struct Line {
        OptionRow row;
        Rect box;
        std::vector<std::string> text;  // the label, wrapped
    };

    static Rect less_box(const Line& line);
    static Rect more_box(const Line& line);
    int hit(int x, int y) const;
    /// Acts on a clicked part. Whether a setting changed.
    bool activate(int id);
    void set_rows_empty();

    render::Texture radio_;  // off and on, side by side
    std::vector<Line> lines_;
    ButtonPress<int, kNone> press_;
    HoldRepeat repeat_;
    int held_ = kNone;  // the stepper button being held
    int hovered_ = kNone;
};

}  // namespace opente::ui
