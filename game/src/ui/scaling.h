#pragma once

// Fitting the UI art, drawn for a 1024x768 screen, to other window sizes. The UI
// is scaled by the player's choice, reduced if needed to fit the window, and
// space left over is filled by repeating a band of each background.

#include <SDL.h>

#include <algorithm>
#include <vector>

namespace opente::ui {

/// The screen size the UI art and layouts are made for.
inline constexpr int kBaseW = 1024;
inline constexpr int kBaseH = 768;

inline constexpr int kMaxUiScale = 4;

/// The chosen UI scale: the player's setting. The developer menu can change it
/// until the settings are next applied.
inline int g_ui_scale = 1;

/// The scale actually used: the chosen one, or less (possibly fractional) where
/// the base layout would not fit in the window.
inline float fitted_ui_scale(int window_w, int window_h) {
    const float fit = std::min(static_cast<float>(window_w) / kBaseW,
                               static_cast<float>(window_h) / kBaseH);
    return std::clamp(fit, 1.0f, static_cast<float>(g_ui_scale));
}

/// The stretch of a source image, along one axis, that may be repeated.
struct Band {
    int start = 0;
    int end   = 0;  // exclusive
};

/// One run copied from source offset `src` to destination offset `dst`.
struct Span {
    int src = 0;
    int dst = 0;
    int len = 0;
};

/// Grows `src_len` pixels to `dst_len` by repeating `band`: the source up to the
/// band's end, whole repeats, one partial repeat, then the rest of the source.
/// A shorter destination is simply cut off.
inline std::vector<Span> band_spans(int src_len, int dst_len, Band band) {
    const int tile = band.end - band.start;
    if (dst_len <= src_len || tile <= 0) return {{0, 0, std::min(src_len, dst_len)}};

    std::vector<Span> spans{{0, 0, band.end}};
    int at = band.end;
    for (int extra = dst_len - src_len; extra > 0; extra -= tile) {
        const int len = std::min(tile, extra);
        spans.push_back({band.start, at, len});
        at += len;
    }
    spans.push_back({band.end, at, src_len - band.end});
    return spans;
}

/// Draws a `src_w` x `src_h` texture at (x, y), widened to `width`.
inline void draw_widened(SDL_Renderer* r, SDL_Texture* tex, int src_w, int src_h,
                         int x, int y, int width, Band columns) {
    for (const Span& s : band_spans(src_w, width, columns)) {
        const SDL_Rect src{s.src, 0, s.len, src_h};
        const SDL_Rect dst{x + s.dst, y, s.len, src_h};
        SDL_RenderCopy(r, tex, &src, &dst);
    }
}

/// Draws a `src_w` x `src_h` texture at (x, y), lengthened to `height`.
inline void draw_heightened(SDL_Renderer* r, SDL_Texture* tex, int src_w, int src_h,
                            int x, int y, int height, Band rows) {
    for (const Span& s : band_spans(src_h, height, rows)) {
        const SDL_Rect src{0, s.src, src_w, s.len};
        const SDL_Rect dst{x, y + s.dst, src_w, s.len};
        SDL_RenderCopy(r, tex, &src, &dst);
    }
}

}  // namespace opente::ui
