#include "ui/option_list.h"

#include <algorithm>

#include "render/font.h"
#include "ui/palette.h"
#include "ui/text_layout.h"

namespace opente::ui {

namespace {

constexpr int kHeadingHeight = 34;
constexpr int kRowHeight = 28;
constexpr int kLineSpacing = 2;
constexpr int kBoxSize = 17;       // a tick box
constexpr int kLabelIndent = 26;   // of a toggle's label, past its box
constexpr int kStepSize = 22;      // a stepper's buttons
constexpr int kValueWidth = 66;    // between them
constexpr int kStepperWidth = 2 * kStepSize + kValueWidth;
constexpr int kStoneBorder = 14;   // the part of the panel's art that frames it
constexpr SDL_Color kGrey = {120, 112, 96, 255};

/// The stretches of source and destination along one axis: a border, the middle
/// repeated, and the other border.
struct Stretch {
    int src, dst, len;
};
std::vector<Stretch> stretches(int src_len, int dst_len) {
    std::vector<Stretch> out{{0, 0, kStoneBorder}};
    const int middle = src_len - 2 * kStoneBorder;
    for (int at = kStoneBorder; at < dst_len - kStoneBorder; at += middle)
        out.push_back({kStoneBorder, at, std::min(middle, dst_len - kStoneBorder - at)});
    out.push_back({src_len - kStoneBorder, dst_len - kStoneBorder, kStoneBorder});
    return out;
}

void outline(SDL_Renderer* renderer, const Rect& box, SDL_Color color) {
    const SDL_Rect rect = box.to_sdl();
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, 255);
    SDL_RenderDrawRect(renderer, &rect);
}

}  // namespace

void draw_stone_panel(SDL_Renderer* renderer, const render::Texture& stone, const Rect& box) {
    if (!stone.valid()) {
        const SDL_Rect rect = box.to_sdl();
        SDL_SetRenderDrawColor(renderer, 40, 34, 28, 255);
        SDL_RenderFillRect(renderer, &rect);
        return;
    }
    for (const Stretch& row : stretches(stone.height(), box.h)) {
        for (const Stretch& column : stretches(stone.width(), box.w)) {
            const SDL_Rect src{column.src, row.src, column.len, row.len};
            const SDL_Rect dst{box.x + column.dst, box.y + row.dst, column.len, row.len};
            SDL_RenderCopy(renderer, stone.handle(), &src, &dst);
        }
    }
}

void draw_text_button(SDL_Renderer* renderer, render::BitmapFont* font, const std::string& label,
                      const Rect& box, bool centre, bool hovered, bool pressed) {
    const Rect line = shifted(box, pressed ? 1 : 0, pressed ? 1 : 0);
    draw_line(renderer, font, label, line, hovered || pressed ? kWhite : kMenuGold, centre, 2);
}

void OptionList::init(SDL_Renderer* renderer, const data::DataRegistry& registry) {
    radio_ = render::Texture::load(
        renderer, registry.game_data_dir() / "sprites" / "ui" / "a_ui" / "stdc" / "radi.png");
}

void OptionList::set_rows_empty() {
    lines_.clear();
    press_.reset();
    held_ = hovered_ = kNone;
}

void OptionList::set_rows(std::vector<OptionRow> rows, const Rect& area,
                          render::FontCache& fonts) {
    set_rows_empty();
    int y = area.y;
    for (OptionRow& row : rows) {
        Line line{std::move(row), {area.x, y, area.w, kRowHeight}, {}};
        const bool heading = line.row.kind == OptionRow::Kind::Heading;
        render::BitmapFont* font = fonts.get("seri", heading ? 14 : 12);
        int width = area.w;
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

int OptionList::hit(int x, int y) const {
    for (int i = 0; i < static_cast<int>(lines_.size()); ++i) {
        const Line& line = lines_[static_cast<std::size_t>(i)];
        if (!line.row.enabled) continue;
        if (line.row.kind == OptionRow::Kind::Toggle && line.box.contains(x, y))
            return i * kParts + kToggle;
        if (line.row.kind != OptionRow::Kind::Stepper) continue;
        if (less_box(line).contains(x, y)) return i * kParts + kLess;
        if (more_box(line).contains(x, y)) return i * kParts + kMore;
    }
    return kNone;
}

bool OptionList::activate(int id) {
    OptionRow& row = lines_[static_cast<std::size_t>(id / kParts)].row;
    if (id % kParts == kToggle) {
        *row.flag = !*row.flag;
        return true;
    }
    const int next = std::clamp(*row.value + (id % kParts == kMore ? row.step : -row.step),
                                row.min, row.max);
    if (next == *row.value) return false;
    *row.value = next;
    return true;
}

bool OptionList::handle_event(const SDL_Event& event, audio::AudioSystem& audio) {
    if (event.type == SDL_MOUSEMOTION) hovered_ = hit(event.motion.x, event.motion.y);
    const int clicked = press_.handle_event(event, audio, [this](int x, int y) {
        return hit(x, y);
    });
    if (event.type == SDL_MOUSEBUTTONUP && event.button.button == SDL_BUTTON_LEFT) held_ = kNone;
    if (event.type == SDL_MOUSEBUTTONDOWN && event.button.button == SDL_BUTTON_LEFT) {
        // A stepper acts as it is pressed, and again while held.
        const int id = hit(event.button.x, event.button.y);
        if (id != kNone && id % kParts != kToggle) {
            held_ = id;
            repeat_.start();
            return activate(id);
        }
    }
    if (clicked != kNone && clicked % kParts == kToggle) return activate(clicked);
    return false;
}

bool OptionList::update(float dt, audio::AudioSystem& audio) {
    if (held_ == kNone || hovered_ != held_ || !repeat_.due(dt)) return false;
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

        const bool lit = hovered_ != kNone && hovered_ / kParts == i;
        SDL_Color color = heading ? kGold : kTan;
        if (row.kind == OptionRow::Kind::Toggle && lit) color = kWhite;
        if (!row.enabled || row.kind == OptionRow::Kind::Note) color = kGrey;

        Rect text = line.box;
        if (row.kind == OptionRow::Kind::Toggle) {
            text.x += kLabelIndent;
            text.w -= kLabelIndent;
            const bool ticked = *row.flag != row.inverted;
            const SDL_Rect src{ticked ? kBoxSize : 0, 0, kBoxSize, kBoxSize};
            const SDL_Rect dst{line.box.x, line.box.y + (line.box.h - kBoxSize) / 2, kBoxSize,
                               kBoxSize};
            if (radio_.valid()) SDL_RenderCopy(renderer, radio_.handle(), &src, &dst);
        }
        stack_lines(*font, line.text, text, true,
                    [&](const std::string& words, const Rect& box) {
                        draw_line(renderer, font, words, box, color, false, 1);
                    });

        if (row.kind != OptionRow::Kind::Stepper) continue;
        const Rect less = less_box(line), more = more_box(line);
        for (const Part part : {kLess, kMore}) {
            const Rect& box = part == kLess ? less : more;
            const int id = i * kParts + part;
            outline(renderer, box, hovered_ == id ? kWhite : kMenuGold);
            draw_text_button(renderer, font, part == kLess ? "-" : "+", box, true,
                             hovered_ == id, held_ == id);
        }
        const std::string value = row.show ? row.show(*row.value) : std::to_string(*row.value);
        draw_line(renderer, font, value,
                  {less.x + kStepSize, line.box.y, kValueWidth, line.box.h}, kWhite, true, 1);
    }
}

}  // namespace opente::ui
