#pragma once

// Market-radius shapes (`Trade Empires.exe` 0x632ab4..0x632bd4): row r of the
// shape with id N covers dy = r - N and dx in [min_dx, max_dx].

namespace opente::world {

struct RowExtent { int min_dx, max_dx; };

/// The 2 * `shape` rows of shape 4/6/8/10, or nullptr for any other id.
inline const RowExtent* radius_rows(int shape) {
    static constexpr RowExtent k4[] =
        {{-2,+1},{-3,+2},{-4,+3},{-4,+3},{-4,+3},{-4,+3},{-3,+2},{-2,+1}};
    static constexpr RowExtent k6[] =
        {{-2,+1},{-4,+3},{-5,+4},{-5,+4},{-6,+5},{-6,+5},
         {-6,+5},{-6,+5},{-5,+4},{-5,+4},{-4,+3},{-2,+1}};
    static constexpr RowExtent k8[] =
        {{-3,+2},{-5,+4},{-6,+5},{-7,+6},{-7,+6},{-8,+7},{-8,+7},{-8,+7},
         {-8,+7},{-8,+7},{-8,+7},{-7,+6},{-7,+6},{-6,+5},{-5,+4},{-3,+2}};
    static constexpr RowExtent k10[] =
        {{-3,+2},{-5,+4},{-7,+6},{-8,+7},{-8,+7},{-9,+8},{-9,+8},{-10,+9},
         {-10,+9},{-10,+9},{-10,+9},{-10,+9},{-10,+9},{-9,+8},{-9,+8},{-8,+7},
         {-8,+7},{-7,+6},{-5,+4},{-3,+2}};
    switch (shape) {
        case 4:  return k4;
        case 6:  return k6;
        case 8:  return k8;
        case 10: return k10;
        default: return nullptr;
    }
}

}  // namespace opente::world
