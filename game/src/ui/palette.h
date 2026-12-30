#pragma once

// The colours shared by the interface's text.

#include <SDL.h>

namespace opente::ui {

inline constexpr SDL_Color kWhite = {255, 255, 255, 255};
inline constexpr SDL_Color kGold = {252, 193, 66, 255};      // titles
inline constexpr SDL_Color kMenuGold = {252, 189, 47, 255};  // the menu screens' text
inline constexpr SDL_Color kTan= {222, 191, 117, 255};      // labels and buttons
inline constexpr SDL_Color kGrey = {120, 112, 96, 255};      // notes and what is unavailable
inline constexpr SDL_Color kPaleBlue = {167, 218, 250, 255};

}  // namespace opente::ui
