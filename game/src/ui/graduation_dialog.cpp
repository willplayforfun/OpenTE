#include "ui/graduation_dialog.h"

#include <algorithm>
#include <utility>

#include "render/font.h"
#include "ui/palette.h"
#include "ui/sprite_draw.h"
#include "ui/text_layout.h"

namespace opente::ui {

namespace {

// The window, where its art puts it; the rects below are relative to its corner.
constexpr Rect kWindow = {58, 40, 374, 510};
constexpr Rect kTitle = {45, 19, 277, 21};
constexpr SDL_Point kEmblem = {16, 62};
constexpr Rect kExplanation = {56, 60, 297, 42};
constexpr Rect kHeldLabel = {64, 117, 257, 18};
constexpr Rect kHeldIcon = {25, 140, 25, 23};
constexpr Rect kHeldName = {64, 140, 257, 24};
constexpr int kHeldStep = 28;
constexpr std::size_t kHeldRows = 3;
constexpr Rect kRoute = {20, 220, 333, 21};

// The two offers: a panel each with its button below.
constexpr std::array<SDL_Point, 2> kPanels = {{{20, 240}, {20, 376}}};
constexpr Rect kIcon = {5, 8, 25, 23};  // these three relative to the panel
constexpr Rect kName = {35, 8, 273, 25};
constexpr Rect kDescription = {5, 38, 324, 45};
constexpr std::array<Rect, 2> kButtons = {{{19, 337, 152, 23}, {19, 471, 152, 23}}};

Rect at(const Rect& part) { return shifted(part, kWindow.x, kWindow.y); }

}  // namespace

GraduationDialog::GraduationDialog(render::SpriteCache& sprites, audio::AudioSystem& audio)
    : sprites_(&sprites), audio_(&audio) {}

void GraduationDialog::open(Content content) {
    content_ = std::move(content);
    open_ = true;
    press_.reset();
    hovered_ = -1;
}

int GraduationDialog::hit(int x, int y) const {
    for (std::size_t i = 0; i < kButtons.size(); ++i)
        if (at(kButtons[i]).contains(x, y)) return static_cast<int>(i);
    return -1;
}

int GraduationDialog::handle_event(const SDL_Event& event) {
    if (event.type == SDL_MOUSEMOTION) hovered_ = hit(event.motion.x, event.motion.y);
    return press_.handle_event(event, *audio_, [this](int x, int y) { return hit(x, y); });
}

std::string GraduationDialog::hint() const {
    return hovered_ < 0 ? std::string() : content_.hints[static_cast<std::size_t>(hovered_)];
}

void GraduationDialog::render(SDL_Renderer* renderer, render::FontCache& fonts) const {
    if (!open_) return;
    dim(renderer, {0, 0, canvas_.x, canvas_.y});
    blit(renderer, *sprites_, "ui.a_ui.grad.back", kWindow.x, kWindow.y);
    blit(renderer, *sprites_, "ui.d_ui.bcmi.grad", kWindow.x + kEmblem.x,
         kWindow.y + kEmblem.y);

    const auto line = [&](const char* face, int size, const std::string& text,
                          const Rect& box, SDL_Color color, bool centred) {
        draw_line(renderer, fonts.get(face, size), text, box, color, centred, 1);
    };
    line("seri", 11, content_.title, at(kTitle), kTan, true);
    draw_paragraph(renderer, fonts.get("sans", 9), content_.explanation, at(kExplanation), kWhite,
                   1);
    line("seri", 11, content_.held_label, at(kHeldLabel), kTan, true);
    for (std::size_t i = 0; i < std::min(content_.held.size(), kHeldRows); ++i) {
        const int down = static_cast<int>(i) * kHeldStep;
        const Rect icon = at(kHeldIcon);
        blit(renderer, *sprites_, content_.held[i].icon, icon.x, icon.y + down);
        line("seri", 11, content_.held[i].name, shifted(at(kHeldName), 0, down), kTan, false);
    }
    line("sans", 9, content_.route, at(kRoute), kWhite, true);

    for (std::size_t i = 0; i < content_.offered.size(); ++i) {
        const Ability& ability = content_.offered[i];
        const auto in_panel = [&](const Rect& part) {
            return at(shifted(part, kPanels[i].x, kPanels[i].y));
        };
        const Rect icon = in_panel(kIcon);
        blit(renderer, *sprites_, ability.icon, icon.x, icon.y);
        line("seri", 14, ability.name, in_panel(kName), kTan, false);
        draw_paragraph(renderer, fonts.get("seri", 10), ability.desc, in_panel(kDescription),
                       kTan, 1);

        const bool down = press_.held(static_cast<int>(i));
        blit_frame(renderer, *sprites_, "ui.a_ui.stdc.xlbu", down, at(kButtons[i]));
        line("seri", 11, ability.name, shifted(at(kButtons[i]), 0, down), kTan, true);
    }
}

}  // namespace opente::ui
