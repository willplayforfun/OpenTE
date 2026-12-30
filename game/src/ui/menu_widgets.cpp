#include "ui/menu_widgets.h"

#include <algorithm>
#include <vector>

#include "ui/palette.h"
#include "ui/text_layout.h"

namespace opente::ui {

namespace {

constexpr int kStoneBorder = 14;  // the part of the panel's art that frames it
// How bright the stone is drawn, out of 255: dim, so that the text on it stands out.
constexpr Uint8 kStoneShade = 100;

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

void fill(SDL_Renderer* renderer, const Rect& box, SDL_Color color) {
    const SDL_Rect rect = box.to_sdl();
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, 255);
    SDL_RenderFillRect(renderer, &rect);
}

}  // namespace

void draw_aligned_line(SDL_Renderer* renderer, render::BitmapFont* font, const std::string& text,
                       const Rect& box, SDL_Color color, TextAlign align) {
    if (!font) return;
    Rect at = box;
    if (align == TextAlign::Right) {
        at.w = font->measure_text(text.c_str());
        at.x = box.x + box.w - at.w - 2;  // room for the shadow
    }
    draw_line(renderer, font, text, at, color, align == TextAlign::Centre, 2);
}

void draw_text_button(SDL_Renderer* renderer, render::BitmapFont* font, const std::string& label,
                      const Rect& box, TextAlign align, bool hovered, bool pressed) {
    Rect at = shifted(box, pressed ? 1 : 0, pressed ? 1 : 0);
    if (align == TextAlign::Right) at.x -= 2;  // buttons stand a little further in
    draw_aligned_line(renderer, font, label, at, hovered || pressed ? kWhite : kMenuGold, align);
}

void draw_outline(SDL_Renderer* renderer, const Rect& box, SDL_Color color, int thickness) {
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, 255);
    for (int inset = 0; inset < thickness; ++inset) {
        const SDL_Rect edge{box.x + inset, box.y + inset, box.w - 2 * inset, box.h - 2 * inset};
        SDL_RenderDrawRect(renderer, &edge);
    }
}

void draw_well(SDL_Renderer* renderer, const Rect& box, SDL_Color edge, int thickness) {
    fill(renderer, box, {0, 0, 0, 255});
    draw_outline(renderer, box, edge, thickness);
}

render::Texture load_stone(SDL_Renderer* renderer, const data::DataRegistry& registry) {
    return render::Texture::load(
        renderer, registry.game_data_dir() / "sprites" / "ui" / "main" / "brik.png");
}

void draw_stone_panel(SDL_Renderer* renderer, const render::Texture& stone, const Rect& box) {
    if (!stone.valid()) {
        fill(renderer, box, {40, 34, 28, 255});
        return;
    }
    SDL_SetTextureColorMod(stone.handle(), kStoneShade, kStoneShade, kStoneShade);
    for (const Stretch& row : stretches(stone.height(), box.h)) {
        for (const Stretch& column : stretches(stone.width(), box.w)) {
            const SDL_Rect src{column.src, row.src, column.len, row.len};
            const SDL_Rect dst{box.x + column.dst, box.y + row.dst, column.len, row.len};
            SDL_RenderCopy(renderer, stone.handle(), &src, &dst);
        }
    }
}

}  // namespace opente::ui
