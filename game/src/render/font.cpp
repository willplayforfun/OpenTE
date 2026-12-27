#include "render/font.h"

#include <SDL_image.h>
#include <SDL_log.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>

#include <nlohmann/json.hpp>

namespace opente::render {

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

namespace {

// Decode the next UTF-8 codepoint from `s`, advancing `s` past it.
// Returns 0xFFFD on encoding error; returns 0 at end-of-string.
uint32_t next_codepoint(const char*& s) {
    const auto b0 = static_cast<uint8_t>(*s);
    if (b0 == 0) return 0;
    ++s;

    if (b0 < 0x80) return b0;

    // Determine byte count and initial bits.
    int extra = 0;
    uint32_t cp = 0;
    if ((b0 & 0xE0) == 0xC0)      { extra = 1; cp = b0 & 0x1F; }
    else if ((b0 & 0xF0) == 0xE0) { extra = 2; cp = b0 & 0x0F; }
    else if ((b0 & 0xF8) == 0xF0) { extra = 3; cp = b0 & 0x07; }
    else return 0xFFFD;

    for (int i = 0; i < extra; ++i) {
        const auto b = static_cast<uint8_t>(*s);
        if ((b & 0xC0) != 0x80) return 0xFFFD;
        cp = (cp << 6) | (b & 0x3F);
        ++s;
    }
    return cp;
}

constexpr int kEnlargedWidth = 2048;

}  // namespace

// ---------------------------------------------------------------------------
// BitmapFont
// ---------------------------------------------------------------------------

BitmapFont::Enlarged::~Enlarged() {
    if (texture) SDL_DestroyTexture(texture);
}

BitmapFont::~BitmapFont() {
    if (atlas_) SDL_DestroyTexture(atlas_);
    SDL_FreeSurface(pixels_);
}

int BitmapFont::codepoint_to_glyph(uint32_t cp) const noexcept {
    if (cp >= cmap_.size()) return 0;
    const int gi = cmap_[cp];
    return (gi < static_cast<int>(glyphs_.size())) ? gi : 0;
}

std::unique_ptr<BitmapFont> BitmapFont::load(SDL_Renderer* renderer,
                                              const std::filesystem::path& json_path) {
    // Read JSON.
    std::ifstream ifs(json_path);
    if (!ifs) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                     "BitmapFont: cannot open '%s'", json_path.string().c_str());
        return nullptr;
    }

    nlohmann::json j;
    try {
        ifs >> j;
    } catch (const std::exception& e) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                     "BitmapFont: JSON parse error in '%s': %s",
                     json_path.string().c_str(), e.what());
        return nullptr;
    }

    // Build atlas texture from the companion PNG.
    const std::string stem = json_path.stem().string();
    const std::filesystem::path png_path = json_path.parent_path() / (stem + "_atlas.png");
    SDL_Surface* surf = IMG_Load(png_path.string().c_str());
    if (!surf) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                     "BitmapFont: IMG_Load('%s') failed: %s",
                     png_path.string().c_str(), IMG_GetError());
        return nullptr;
    }
    SDL_Texture* tex = SDL_CreateTextureFromSurface(renderer, surf);
    SDL_Surface* pixels = SDL_ConvertSurfaceFormat(surf, SDL_PIXELFORMAT_RGBA32, 0);
    SDL_FreeSurface(surf);
    if (!tex) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                     "BitmapFont: SDL_CreateTextureFromSurface failed: %s",
                     SDL_GetError());
        SDL_FreeSurface(pixels);
        return nullptr;
    }
    SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);

    // Populate font.
    auto font = std::unique_ptr<BitmapFont>(new BitmapFont());
    font->atlas_ = tex;
    font->pixels_ = pixels;

    const auto& m = j.at("metrics");
    font->ascender_   = m.at("ascender").get<int>();
    font->descender_  = m.at("descender").get<int>();
    font->line_height_ = m.at("line_height").get<int>();

    // Dense cmap.
    const auto& jcmap = j.at("cmap");
    font->cmap_.reserve(jcmap.size());
    for (const auto& v : jcmap)
        font->cmap_.push_back(v.get<uint16_t>());

    // Glyph table.
    const auto& jglyphs = j.at("glyphs");
    font->glyphs_.reserve(jglyphs.size());
    for (const auto& g : jglyphs) {
        GlyphInfo gi{};
        gi.atlas_x = g.at("atlas_x").get<int>();
        gi.atlas_y = g.at("atlas_y").get<int>();
        gi.slot_w  = g.at("slot_w").get<int>();
        gi.ink_h   = g.at("ink_h").get<int>();
        gi.advance = g.at("advance").get<int>();
        gi.y_off   = g.value("y_off", 0);
        font->glyphs_.push_back(gi);
    }

    return font;
}

const BitmapFont::Enlarged& BitmapFont::enlarged(SDL_Renderer* renderer, int factor) const {
    auto& slot = enlarged_[static_cast<std::size_t>(factor - kMinEnlargement)];
    if (slot) return *slot;
    slot = std::make_unique<Enlarged>();
    if (!pixels_) return *slot;

    // Lay the glyphs out in rows, each with a border one pixel wide.
    int x = 0, y = 0, row_h = 0;
    slot->glyphs.reserve(glyphs_.size());
    for (const GlyphInfo& g : glyphs_) {
        const int w = std::max(g.slot_w, 0) * factor + 2;
        const int h = std::max(g.ink_h, 0) * factor + 2;
        if (x + w > kEnlargedWidth) {
            x = 0;
            y += row_h;
            row_h = 0;
        }
        slot->glyphs.push_back({x, y, w, h});
        x += w;
        row_h = std::max(row_h, h);
    }

    SDL_Surface* big = SDL_CreateRGBSurfaceWithFormat(0, kEnlargedWidth, y + row_h, 32,
                                                      SDL_PIXELFORMAT_RGBA32);
    if (!big) return *slot;
    // The ink is white everywhere, clear pixels too, so that filtering between
    // ink and nothing does not darken the edges.
    SDL_FillRect(big, nullptr, SDL_MapRGBA(big->format, 255, 255, 255, 0));

    const auto row = [](SDL_Surface* surface, int line) {
        return reinterpret_cast<Uint32*>(static_cast<Uint8*>(surface->pixels) +
                                         line * surface->pitch);
    };
    for (std::size_t i = 0; i < glyphs_.size(); ++i) {
        const GlyphInfo& g = glyphs_[i];
        const SDL_Rect& cell = slot->glyphs[i];
        for (int dy = 0; dy < cell.h - 2; ++dy) {
            const int sy = g.atlas_y + dy / factor;
            if (sy >= pixels_->h) break;
            const Uint32* from = row(pixels_, sy);
            Uint32* to = row(big, cell.y + 1 + dy) + cell.x + 1;
            for (int dx = 0; dx < cell.w - 2; ++dx) {
                const int sx = g.atlas_x + dx / factor;
                if (sx >= pixels_->w) break;
                Uint8 r = 0, gr = 0, b = 0, a = 0;
                SDL_GetRGBA(from[sx], pixels_->format, &r, &gr, &b, &a);
                to[dx] = SDL_MapRGBA(big->format, 255, 255, 255, a);
            }
        }
    }

    slot->texture = SDL_CreateTextureFromSurface(renderer, big);
    SDL_FreeSurface(big);
    if (!slot->texture) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                     "BitmapFont: cannot create an enlarged atlas: %s", SDL_GetError());
        return *slot;
    }
    SDL_SetTextureBlendMode(slot->texture, SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(slot->texture, SDL_ScaleModeLinear);
    return *slot;
}

void BitmapFont::copy_glyph(SDL_Renderer* renderer, int index, int x, int y,
                            SDL_Color color) const {
    const GlyphInfo& g = glyphs_[static_cast<std::size_t>(index)];

    float scale = 1.0f, scale_y = 1.0f;
    SDL_RenderGetScale(renderer, &scale, &scale_y);
    // At a whole-number scale point sampling is exact.
    if (scale > 1.0f &&std::abs(scale - std::round(scale)) > 0.001f) {
        const int factor = std::min(static_cast<int>(std::ceil(scale)), kMaxEnlargement);
        const Enlarged& big = enlarged(renderer, factor);
        if (big.texture) {
            const SDL_Rect& src = big.glyphs[static_cast<std::size_t>(index)];
            // Screen pixels to a pixel of the enlarged atlas.
            const float texel = scale / factor;
            // The ink starts on a whole screen pixel, so that a letter looks the
            // same wherever it is; the border lies outside it.
            const float px = std::round(x * scale) - texel;
            const float py = std::round(y * scale) - texel;
            const SDL_FRect dst{px / scale, py / scale,
                                src.w * texel / scale, src.h * texel / scale};
            SDL_SetTextureColorMod(big.texture, color.r, color.g, color.b);
            SDL_SetTextureAlphaMod(big.texture, color.a);
            SDL_RenderCopyF(renderer, big.texture, &src, &dst);
            return;
        }
    }

    const SDL_Rect src{g.atlas_x, g.atlas_y, g.slot_w, g.ink_h};
    const SDL_Rect dst{x, y, g.slot_w, g.ink_h};
    SDL_SetTextureColorMod(atlas_, color.r, color.g, color.b);
    SDL_SetTextureAlphaMod(atlas_, color.a);
    SDL_RenderCopy(renderer, atlas_, &src, &dst);
}

void BitmapFont::draw_text(SDL_Renderer* renderer,
                           const char* text,
                           int x, int baseline_y,
                           SDL_Color color) const {
    if (!atlas_ || !text) return;

    const char* p = text;
    while (*p) {
        const uint32_t cp = next_codepoint(p);
        if (cp == 0) break;

        const int gi = codepoint_to_glyph(cp);
        const GlyphInfo& g = glyphs_[gi];
        // The glyph's ink top goes at baseline_y + y_off, so its baseline falls
        // at baseline_y (y_off is negative for above-baseline ink).
        if (g.ink_h > 0 && g.slot_w > 0)
            copy_glyph(renderer, gi, x, baseline_y + g.y_off, color);
        x += g.advance;
    }
}

void BitmapFont::draw_text_shadowed(SDL_Renderer* renderer,
                                    const char* text,
                                    int x, int baseline_y,
                                    SDL_Color color,
                                    SDL_Color shadow,
                                    int dx, int dy) const {
    draw_text(renderer, text, x + dx, baseline_y + dy, shadow);
    draw_text(renderer, text, x, baseline_y, color);
}

int BitmapFont::measure_text(const char* text) const {
    int w = 0;
    const char* p = text;
    while (*p) {
        const uint32_t cp = next_codepoint(p);
        if (cp == 0) break;
        w += glyphs_[codepoint_to_glyph(cp)].advance;
    }
    return w;
}

// ---------------------------------------------------------------------------
// Rich-text rendering (<b> bold, <o> outline)
// ---------------------------------------------------------------------------

void BitmapFont::draw_rich_text(SDL_Renderer* renderer,
                                 const char* text,
                                 int x, int baseline_y,
                                 SDL_Color color) const {
    if (!atlas_ || !text) return;

    bool bold = false, outline = false;
    const char* p = text;

    while (*p) {
        if (*p == '<') {
            if (strncmp(p, "<b>",  3) == 0) { bold = true;    p += 3; continue; }
            if (strncmp(p, "</b>", 4) == 0) { bold = false;   p += 4; continue; }
            if (strncmp(p, "<o>",  3) == 0) { outline = true; p += 3; continue; }
            if (strncmp(p, "</o>", 4) == 0) { outline = false; p += 4; continue; }
        }

        const uint32_t cp = next_codepoint(p);
        if (cp == 0) break;

        const int gi = codepoint_to_glyph(cp);
        const GlyphInfo& g = glyphs_[gi];
        if (g.ink_h <= 0 || g.slot_w <= 0) { x += g.advance; continue; }
        const int y = baseline_y + g.y_off;

        if (outline) {
            constexpr SDL_Color kOutline{0, 0, 0, 220};
            for (int oy = -1; oy <= 1; ++oy) {
                for (int ox = -1; ox <= 1; ++ox) {
                    if (ox == 0 && oy == 0) continue;
                    copy_glyph(renderer, gi, x + ox, y + oy, kOutline);
                }
            }
        }
        copy_glyph(renderer, gi, x, y, color);
        if (bold && !outline) copy_glyph(renderer, gi, x + 1, y, color);

        x += g.advance;
    }
}

void BitmapFont::draw_rich_text_shadowed(SDL_Renderer* renderer,
                                          const char* text,
                                          int x, int baseline_y,
                                          SDL_Color color,
                                          SDL_Color shadow,
                                          int dx, int dy) const {
    draw_rich_text(renderer, text, x + dx, baseline_y + dy, shadow);
    draw_rich_text(renderer, text, x, baseline_y, color);
}

int BitmapFont::measure_rich_text(const char* text) const {
    int w = 0;
    const char* p = text;
    while (*p) {
        if (*p == '<') {
            if (strncmp(p, "<b>",  3) == 0) { p += 3; continue; }
            if (strncmp(p, "</b>", 4) == 0) { p += 4; continue; }
            if (strncmp(p, "<o>",  3) == 0) { p += 3; continue; }
            if (strncmp(p, "</o>", 4) == 0) { p += 4; continue; }
        }
        const uint32_t cp = next_codepoint(p);
        if (cp == 0) break;
        w += glyphs_[codepoint_to_glyph(cp)].advance;
    }
    return w;
}


}  // namespace opente::render
