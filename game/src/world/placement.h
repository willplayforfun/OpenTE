#pragma once

// Building placement legality, ported from the original's click/commit check
// (`Trade Empires.exe` 0x4ac8e0 and its per-tile test 0x4640c0). Addresses in
// comments are in that EXE; the rules are written up in the RE project's
// `documentation/extracted/building-placement-re.md`.

#include <map>
#include <string>

#include "data/types.h"
#include "world/region.h"

namespace opente::world {

using BuildingTable = std::map<std::string, data::Building>;

/// The tiles a building of `type` at `(x, y)` would take up.
PlacedBuilding make_placed(const std::string& id, const data::Building& type, int x, int y);

/// Returns nullptr if `type` may be built at `(x, y)` with `money` in hand,
/// else the `uist.mess.<code>` key of the first failing check.
const char* check_placement(const Region& region, const BuildingTable& table,
                            const data::Building& type, int x, int y, int money);

/// Whether tile `(tx, ty)` lies in the market-radius shape (4/6/8/10) centred
/// on `(cx, cy)` (0x466ed0).
bool in_radius(int shape, int cx, int cy, int tx, int ty);

}  // namespace opente::world
