#include "ui/option_list.h"

#include <algorithm>

#include "render/font.h"
#include "ui/menu_widgets.h"
#include "ui/palette.h"
#include "ui/text_layout.h"

namespace opente::ui {

namespace {

using Part = OptionHit::Part;

constexpr int kHeadingHeight = 34;
constexpr int kRowHeight = 28;
constexpr int kLineSpacing = 2;
constexpr int kHeadingGap = 16;    // above a heading that follows other rows
constexpr int kBoxSize = 17;       // a tick box
constexpr int kChoiceW = 40;       // a box of a choice
constexpr int kChoiceGap = 6;
constexpr int kLabelIndent = 26;   // of a toggle's label, past its box
constexpr int kStepSize = 22;      // a stepper's buttons
constexpr int kValueWidth = 66;    // between them
constexpr int kStepperWidth = 2 * kStepSize + kValueWidth;

/// The mark in a ticked box of `kBoxSize`, three pixels thick.
void tick(SDL_Renderer* renderer, const Rect& box, SDL_Color color) {
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, 255);
    for (int down = 0; down < 3; ++down) {
        const int y = box.y + down;
        SDL_RenderDrawLine(renderer, box.x + 3, y + 7, box.x + 6, y + 10);
        SDL_RenderDrawLine(renderer, box.x + 6, y + 10, box.x + 13, y + 3);
    }
}

}  // namespace

void OptionList::clear() {
    lines_.clear();
    press_.reset();
    held_ = hovered_ = {};
}

void OptionList::set_rows(std::vector<OptionRow> rows, const Rect& area,
                          render::FontCache& fonts) {
    clear();
    int y = area.y;
    for (OptionRow& row : rows) {
        Line line{std::move(row), {area.x, y, area.w, kRowHeight}, {}};
        const bool heading = line.row.kind == OptionRow::Kind::Heading;
        if (heading && !lines_.empty()) line.box.y = y += kHeadingGap;
        render::BitmapFont* font = fonts.get("seri", heading ? 14 : 12);
        int width = area.w;
        if (line.row.kind == OptionRow::Kind::Choice) {
            // As wide as the longest of the choices needs.
            line.choice_w = kChoiceW;
            for (const std::string& choice : line.row.choices)
                if (font)
                    line.choice_w = std::max(line.choice_w,
                                             font->measure_text(choice.c_str()) + 12);
            width -= static_cast<int>(line.row.choices.size()) * (line.choice_w + kChoiceGap) + 4;
        }
        if (line.row.kind == OptionRow::Kind::Toggle) width -= kLabelIndent;
        if (line.row.kind == OptionRow::Kind::Stepper) width -= kStepperWidth + 10;
        if (font) line.text = wrap_text(*font, line.row.label, width);
        const int text = font ? cell_height(*font) * static_cast<int>(line.text.size()) : 0;
        line.box.h = std::max(heading ? kHeadingHeight : kRowHeight, text + kLineSpacing);
        y += line.box.h;
        lines_.push_back(std::move(line));
    }
}

Rect OptionList::less_box(const Line& line) {
    return {line.box.x + line.box.w - kStepperWidth,
            line.box.y + (line.box.h - kStepSize) / 2, kStepSize, kStepSize};
}

Rect OptionList::more_box(const Line& line) {
    return shifted(less_box(line), kStepSize + kValueWidth, 0);
}

Rect OptionList::choice_box(const Line& line, int choice) {
    const int count = static_cast<int>(line.row.choices.size());
    const int left =
        line.box.x + line.box.w - count * (line.choice_w + kChoiceGap) + kChoiceGap;
    return {left + choice * (line.choice_w + kChoiceGap),
            line.box.y + (line.box.h - kStepSize) / 2, line.choice_w, kStepSize};
}

OptionHit OptionList::hit(int x, int y) const {
    for (int i = 0; i < static_cast<int>(lines_.size()); ++i) {
        const Line& line = lines_[static_cast<std::size_t>(i)];
        if (!line.row.enabled) continue;
        if (line.row.kind == OptionRow::Kind::Toggle && line.box.contains(x, y))
            return {Part::Toggle, i};
        if (line.row.kind == OptionRow::Kind::Button && line.box.contains(x, y))
            return {Part::Button, i};
        if (line.row.kind == OptionRow::Kind::Choice) {
            for (int c = 0; c < static_cast<int>(line.row.choices.size()); ++c)
                if (choice_box(line, c).contains(x, y)) return {Part::Choice, i, c};
        }
        if (line.row.kind != OptionRow::Kind::Stepper) continue;
        if (less_box(line).contains(x, y)) return {Part::Less, i};
        if (more_box(line).contains(x, y)) return {Part::More, i};
    }
    return {};
}

bool OptionList::activate(const OptionHit& target) {
    OptionRow& row = lines_[static_cast<std::size_t>(target.row)].row;
    if (target.part == Part::Toggle) {
        *row.flag = !*row.flag;
        return true;
    }
    if (target.part == Part::Button) {
        *row.flag = true;
        return true;
    }
    const int step = target.part == Part::More ? row.step : -row.step;
    const int next = target.part == Part::Choice ? row.min + target.choice
                                                 : std::clamp(*row.value + step, row.min, row.max);
    if (next == *row.value) return false;
    *row.value = next;
    return true;
}

bool OptionList::handle_event(const SDL_Event& event, audio::AudioSystem& audio) {
    if (event.type == SDL_MOUSEMOTION) hovered_ = hit(event.motion.x, event.motion.y);
    const OptionHit clicked =
        press_.handle_event(event, audio, [this](int x, int y) { return hit(x, y); });
    if (event.type == SDL_MOUSEBUTTONUP && event.button.button == SDL_BUTTON_LEFT) held_ = {};
    if (event.type == SDL_MOUSEBUTTONDOWN && event.button.button == SDL_BUTTON_LEFT) {
        // A stepper acts as it is pressed, and again while held.
        const OptionHit target = hit(event.button.x, event.button.y);
        if (target.stepper()) {
            held_ = target;
            repeat_.start();
            return activate(target);
        }
    }
    return clicked.part != Part::None && !clicked.stepper() && activate(clicked);
}

bool OptionList::update(float dt, audio::AudioSystem& audio) {
    if (held_.part == Part::None || !(hovered_ == held_) || !repeat_.due(dt)) return false;
    if (!activate(held_)) return false;
    audio.button_down();
    return true;
}

void OptionList::render(SDL_Renderer* renderer, render::FontCache& fonts) const {
    for (int i = 0; i < static_cast<int>(lines_.size()); ++i) {
        const Line& line = lines_[static_cast<std::size_t>(i)];
        const OptionRow& row = line.row;
        const bool heading = row.kind == OptionRow::Kind::Heading;
        render::BitmapFont* font = fonts.get("seri", heading ? 14 : 12);
        if (!font) continue;

        const bool lit = hovered_.part != Part::None && hovered_.row == i;
        SDL_Color color = heading ? kGold : kTan;
        if (row.kind == OptionRow::Kind::Toggle && lit) color = kWhite;
        if (!row.enabled || row.kind == OptionRow::Kind::Note) color = kGrey;

        Rect text = line.box;
        if (row.kind == OptionRow::Kind::Button) {
            draw_outline(renderer, {line.box.x, line.box.y + 2, line.box.w, line.box.h - 4},
                         lit ? kWhite : kMenuGold);
            draw_line(renderer, font, row.label, line.box, lit ? kWhite : kTan, true, 1);
            continue;
        }
        if (row.kind == OptionRow::Kind::Toggle) {
            text.x += kLabelIndent;
            text.w -= kLabelIndent;
            const bool ticked = *row.flag != row.inverted;
            const Rect box{line.box.x, line.box.y + (line.box.h - kBoxSize) / 2, kBoxSize,
                           kBoxSize};
            draw_well(renderer, box, !row.enabled ? kGrey : lit ? kWhite : kMenuGold);
            if (ticked) tick(renderer, box, row.enabled ? kMenuGold : kGrey);
        }
        stack_lines(*font, line.text, text, true,
                    [&](const std::string& words, const Rect& box) {
                        draw_line(renderer, font, words, box, color, false, 1);
                    });

        if (row.kind == OptionRow::Kind::Choice) {
            for (int c = 0; c < static_cast<int>(row.choices.size()); ++c) {
                const Rect box = choice_box(line, c);
                const bool chosen = *row.value == row.min + c;
                const bool over = hovered_ == OptionHit{Part::Choice, i, c};
                draw_well(renderer, box, chosen ? kMenuGold : over ? kWhite : kBoxEdge,
                          chosen ? 2 : 1);
                draw_line(renderer, font, row.choices[static_cast<std::size_t>(c)], box,
                          chosen || over ? kWhite : kTan, true, 1);
            }
        }
        if (row.kind != OptionRow::Kind::Stepper) continue;
        const Rect less = less_box(line), more = more_box(line);
        for (const Part part : {Part::Less, Part::More}) {
            const Rect& box = part == Part::Less ? less : more;
            const OptionHit button{part, i};
            draw_outline(renderer, box, hovered_ == button ? kWhite : kMenuGold);
            draw_text_button(renderer, font, part == Part::Less ? "-" : "+", box,
                             TextAlign::Centre, hovered_ == button, held_ == button);
        }
        const std::string value = row.show ? row.show(*row.value) : std::to_string(*row.value);
        draw_line(renderer, font, value,
                  {less.x + kStepSize, line.box.y, kValueWidth, line.box.h}, kWhite, true, 1);
    }
}

}  // namespace opente::ui
