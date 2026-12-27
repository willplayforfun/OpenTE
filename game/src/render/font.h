#pragma once

#include <array>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include <SDL.h>

namespace opente::render {

/// Bitmap font loaded from an extracted Trade Empires glyph atlas.
///
/// Each face/size pair (e.g. "clea" at 12pt) is one BitmapFont instance.
/// Load with BitmapFont::load(); draw with draw_text().
///
/// Atlas format (written by the extractor's `sprites/font.py`):
///   - RGBA PNG, white ink (R=G=B=255), alpha = glyph coverage [0-255].
///   - Stored top-down (no Y-flip).
///   - Source rect for glyph i:
///       x = glyphs[i].atlas_x,  y = glyphs[i].atlas_y,
///       w = glyphs[i].slot_w,   h = glyphs[i].ink_h
///   - Destination: (cursor_x, baseline_y + glyphs[i].y_off)
///     y_off is the offset from the baseline to the top of the glyph's ink
///     (negative = above the baseline), so each glyph lands at its correct
///     height regardless of cap/x-height/descender.
///
/// Text colour is applied via SDL_SetTextureColorMod.
/// SDL_BLENDMODE_BLEND is set on the texture at load time.
///
/// Where the renderer's scale is not a whole number, point sampling would make
/// some strokes wider than others. Text is then drawn from an atlas enlarged by
/// the next whole number up, with hard edges, and shrunk to size with linear
/// filtering. Only text is filtered; the rest of the art is point sampled.
class BitmapFont {
public:
    ~BitmapFont();

    BitmapFont(const BitmapFont&)            = delete;
    BitmapFont& operator=(const BitmapFont&) = delete;

    /// Loads the font from `json_path` (e.g. `.../game_data/fonts/clea_12pt.json`).
    /// The PNG atlas is expected at the same directory with the `_atlas.png` suffix.
    /// Returns nullptr on failure (missing file, parse error, SDL texture error).
    static std::unique_ptr<BitmapFont> load(SDL_Renderer* renderer,
                                            const std::filesystem::path& json_path);

    /// Draws UTF-8 text with its baseline at (x, baseline_y).
    /// `color` sets the ink colour; alpha is multiplied with glyph coverage.
    void draw_text(SDL_Renderer* renderer,
                   const char* text,
                   int x, int baseline_y,
                   SDL_Color color) const;

    /// Draws `text` with a drop shadow: a shadow pass in `shadow` at
    /// (x+dx, baseline_y+dy), then the main pass in `color`. All UI
    /// text has a 1px shadow. (Inline <o> outline markup is a separate,
    /// symmetric effect.)
    void draw_text_shadowed(SDL_Renderer* renderer,
                            const char* text,
                            int x, int baseline_y,
                            SDL_Color color,
                            SDL_Color shadow = SDL_Color{0, 0, 0, 255},
                            int dx = 1, int dy = 1) const;

    /// Returns the pixel width of `text` (sum of advance widths).
    int measure_text(const char* text) const;

    // There is no small-caps helper: the lowercase glyphs of `seri` and `sans`
    // are small capitals already. Just draw the text in that face.

    /// Rich-text rendering: supports <b>...</b> (1px horizontal smear bold)
    /// and <o>...</o> (1px symmetric outline) inline markup.
    void draw_rich_text(SDL_Renderer* renderer, const char* text,
                        int x, int baseline_y, SDL_Color color) const;
    void draw_rich_text_shadowed(SDL_Renderer* renderer, const char* text,
                                 int x, int baseline_y, SDL_Color color,
                                 SDL_Color shadow = SDL_Color{0, 0, 0, 255},
                                 int dx = 1, int dy = 1) const;
    int measure_rich_text(const char* text) const;

    int line_height() const noexcept { return line_height_; }
    int ascender()    const noexcept { return ascender_; }
    int descender()   const noexcept { return descender_; }

private:
    struct GlyphInfo {
        int atlas_x = 0;
        int atlas_y = 0;   // top of ink in the atlas PNG
        int slot_w  = 0;
        int ink_h   = 0;
        int advance = 0;
        int y_off   = 0;   // baseline -> top-of-ink offset (negative = above)
    };

    /// The atlas with every font pixel made a square of several, and a clear
    /// border round each glyph so that filtering cannot pick up its neighbours.
    struct Enlarged {
        ~Enlarged();
        SDL_Texture*          texture = nullptr;
        std::vector<SDL_Rect> glyphs;  // each with its border
    };
    static constexpr int kMinEnlargement = 2;
    static constexpr int kMaxEnlargement = 4;

    BitmapFont() = default;

    /// Built when first asked for. Its texture is null if that failed.
    const Enlarged& enlarged(SDL_Renderer* renderer, int factor) const;

    /// Draws glyph `index` with the top left of its ink at (x, y).
    void copy_glyph(SDL_Renderer* renderer, int index, int x, int y,
                    SDL_Color color) const;

    // Map a Unicode codepoint to a glyph index via the dense cmap array.
    int codepoint_to_glyph(uint32_t cp) const noexcept;

    SDL_Texture* atlas_     = nullptr;
    SDL_Surface* pixels_    = nullptr;  // the atlas, RGBA32, to enlarge from
    int          line_height_ = 0;
    int          ascender_    = 0;
    int          descender_   = 0;   // positive = below baseline

    std::vector<uint16_t> cmap_;     // dense: cmap[cp] = glyph_index
    std::vector<GlyphInfo> glyphs_;

    mutable std::array<std::unique_ptr<Enlarged>,
                       kMaxEnlargement - kMinEnlargement + 1> enlarged_;
};

}  // namespace opente::render
