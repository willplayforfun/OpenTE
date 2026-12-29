#include "ui/text_layout.h"

#include <sstream>

namespace opente::ui {

int cell_height(const render::BitmapFont& font) {
    return font.ascender() + font.descender() + 1;
}

void draw_line(SDL_Renderer* renderer, render::BitmapFont* font,
               const std::string& text, const Rect& box, SDL_Color color,
               bool center, int shadow) {
    if (!font || text.empty()) return;
    const int x = center ? box.x + (box.w - font->measure_rich_text(text.c_str())) / 2
                         : box.x;
    const int baseline = box.y + (box.h - cell_height(*font)) / 2 + font->ascender();
    font->draw_rich_text_shadowed(renderer, text.c_str(), x, baseline, color,
                                  {0, 0, 0, 255}, shadow, shadow);
}

void draw_clipped_line(SDL_Renderer* renderer, render::BitmapFont* font,
                       const std::string& text, const Rect& box, SDL_Color color,
                       bool center, int shadow) {
    const bool clipped = SDL_RenderIsClipEnabled(renderer);
    SDL_Rect outer{};
    SDL_RenderGetClipRect(renderer, &outer);
    SDL_Rect clip = box.to_sdl();
    if (clipped && !SDL_IntersectRect(&outer, &clip, &clip)) return;
    SDL_RenderSetClipRect(renderer, &clip);
    draw_line(renderer, font, text, box, color, center, shadow);
    SDL_RenderSetClipRect(renderer, clipped ? &outer : nullptr);
}

render::BitmapFont* fit_width(render::FontCache& fonts, const char* face, int size,
                              const std::string& text, int width) {
    render::BitmapFont* font = nullptr;
    for (; size >= 8; --size) {
        font = fonts.get(face, size);
        if (font && font->measure_rich_text(text.c_str()) <= width) break;
    }
    return font;
}

std::vector<std::string> wrap_text(const render::BitmapFont& font,
                                   const std::string& text, int width) {
    std::vector<std::string> lines;
    std::istringstream paragraphs(text);
    std::string paragraph;
    while (std::getline(paragraphs, paragraph)) {
        std::istringstream words(paragraph);
        std::string word;
        std::string line;
        while (words >> word) {
            const std::string longer = line.empty() ? word : line + " " + word;
            if (!line.empty() && font.measure_rich_text(longer.c_str()) > width) {
                lines.push_back(line);
                line = word;
            } else {
                line = longer;
            }
        }
        lines.push_back(line);
    }
    return lines;
}

void draw_paragraph(SDL_Renderer* renderer, render::BitmapFont* font,
                    const std::string& text, const Rect& box, SDL_Color color,
                    int shadow) {
    if (!font) return;
    int baseline = box.y + font->ascender();
    for (const std::string& line : wrap_text(*font, text, box.w)) {
        font->draw_rich_text_shadowed(renderer, line.c_str(), box.x, baseline, color,
                                      {0, 0, 0, 255}, shadow, shadow);
        baseline += cell_height(*font);
    }
}

render::BitmapFont* fit_font(render::FontCache& fonts, const std::string& text,
                             int width, int height) {
    render::BitmapFont* font = nullptr;
    for (const int pt : {12, 11, 10}) {
        font = fonts.get("clea", pt);
        if (!font) continue;
        const int lines = static_cast<int>(wrap_text(*font, text, width).size());
        if (lines * cell_height(*font) <= height) break;
    }
    return font;
}

void dim(SDL_Renderer* renderer, const Rect& box) {
    const SDL_Rect rect = box.to_sdl();
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 128);
    SDL_RenderFillRect(renderer, &rect);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
}

void replace_token(std::string& text, const std::string& token,
                   const std::string& value) {
    const std::size_t at = text.find(token);
    if (at != std::string::npos) text.replace(at, token.size(), value);
}

std::string fill_placeholders(const std::string& text, const std::vector<std::string>& values) {
    std::string out;
    std::size_t from = 0;
    while (true) {
        const std::size_t open = text.find('[', from);
        const std::size_t close =
            open == std::string::npos ? std::string::npos : text.find(']', open);
        if (close == std::string::npos) break;
        out.append(text, from, open - from);
        const int number = text[open + 1] - '0';
        if (number >= 1 && number <= static_cast<int>(values.size()))
            out += values[static_cast<std::size_t>(number - 1)];
        else
            out.append(text, open, close - open + 1);
        from = close + 1;
    }
    return out.append(text, from, std::string::npos);
}

}  // namespace opente::ui
