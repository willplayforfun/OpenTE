#include "gameplay/view_common.h"

#include <sstream>

namespace opente::gameplay {

SpriteCache::SpriteCache(SDL_Renderer* renderer, const data::DataRegistry& registry)
    : renderer_(renderer), registry_(&registry) {
    for (const data::SpriteEntry& s : registry.manifest().sprites)
        if (s.id.rfind("ui.a_ui.", 0) == 0) files_[s.id] = s.file;
}

const render::Texture* SpriteCache::get(const std::string& id) {
    auto it = textures_.find(id);
    if (it == textures_.end()) {
        const auto file = files_.find(id);
        if (file == files_.end()) return nullptr;
        it = textures_.emplace(id, render::Texture::load(
                 renderer_, registry_->game_data_dir() / file->second)).first;
    }
    return it->second.valid() ? &it->second : nullptr;
}

int cell_height(const render::BitmapFont& font) {
    return font.ascender() + font.descender() + 1;
}

void draw_line(SDL_Renderer* renderer, render::BitmapFont* font,
               const std::string& text, const ui::Rect& box, SDL_Color color,
               bool center, int shadow) {
    if (!font || text.empty()) return;
    const int x = center ? box.x + (box.w - font->measure_rich_text(text.c_str())) / 2
                         : box.x;
    const int baseline = box.y + (box.h - cell_height(*font)) / 2 + font->ascender();
    font->draw_rich_text_shadowed(renderer, text.c_str(), x, baseline, color,
                                  {0, 0, 0, 255}, shadow, shadow);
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
                    const std::string& text, const ui::Rect& box, SDL_Color color,
                    int shadow) {
    if (!font) return;
    int baseline = box.y + font->ascender();
    for (const std::string& line : wrap_text(*font, text, box.w)) {
        font->draw_rich_text_shadowed(renderer, line.c_str(), box.x, baseline, color,
                                      {0, 0, 0, 255}, shadow, shadow);
        baseline += cell_height(*font);
    }
}

void replace_token(std::string& text, const std::string& token,
                   const std::string& value) {
    const std::size_t at = text.find(token);
    if (at != std::string::npos) text.replace(at, token.size(), value);
}

}  // namespace opente::gameplay
