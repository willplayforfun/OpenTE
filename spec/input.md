# Input

This document specifies input handling: event flow, camera controls, tile
picking, and the building-placement / pathway-construction interaction. The
placement-legality rules are **ported from the original** (the most
thoroughly decoded subsystem in the RE work) since they directly define core
gameplay ("can I build here?"); the input *handling code* itself (event loop,
state machine) is a clean SDL2-based design.

## Event flow

```cpp
void App::handle_event(const SDL_Event& e) {
    if (ui.handle_event(e)) return;       // ui.md widgets get first refusal
    switch (e.type) {
        case SDL_KEYDOWN:    input_state.on_key_down(e.key); break;
        case SDL_KEYUP:      input_state.on_key_up(e.key); break;
        case SDL_MOUSEMOTION: input_state.on_mouse_move(e.motion); break;
        case SDL_MOUSEBUTTONDOWN: input_state.on_mouse_down(e.button); break;
        case SDL_MOUSEBUTTONUP:   input_state.on_mouse_up(e.button); break;
        case SDL_MOUSEWHEEL: camera.on_wheel(e.wheel); break;
        case SDL_QUIT: running = false; break;
    }
}
```

`InputState` is a small state machine with modes:

```cpp
enum class InputMode { Default, PlacingBuilding, PlacingPathway, ... };
```

UI widgets (toolbars, dialogs) consume input first; world input (camera,
placement) only runs if no widget claimed the event. This is the standard
"UI on top" layering — see [ui.md](ui.md).

## Camera controls

- **Pan**: arrow keys (continuous, while held) and/or edge-scroll (cursor
  near viewport edge) and middle-mouse-drag. All adjust
  `Camera::world_pixel_offset` ([rendering.md](rendering.md)).
- **Zoom**: mouse wheel adjusts `Camera::zoom`, clamped per config.
- These reuse the spike's existing arrow-key movement code
  (`OpenTE/game/src/core/app.cpp`'s `kMoveStep` handling), generalized from
  "move the sprite" to "move the camera".

## Tile picking

Convert mouse position (screen space) to a tile coordinate using
[rendering.md](rendering.md)'s inverse isometric projection:

```cpp
glm::ivec2 pick_tile(glm::vec2 mouse_screen, const Camera& cam) {
    glm::vec2 world_px = mouse_screen / cam.zoom + cam.world_pixel_offset;
    float tx = (world_px.x / (TILE_W/2) + world_px.y / (TILE_H/2)) / 2.0f;
    float ty = (world_px.y / (TILE_H/2) - world_px.x / (TILE_W/2)) / 2.0f;
    return { (int)std::floor(tx), (int)std::floor(ty) };
}
```

Out-of-bounds results (`tx`/`ty` outside `[0, width)`/`[0, height)`) are
valid — callers (placement preview, etc.) should check bounds and treat
out-of-bounds as "no tile hovered".

This formula matches the original's tile-picking implementation
(confirmed by RE analysis) — the clone's direct floor-based computation
replaces the original's precomputed lookup-table optimization, which isn't
needed at this scale.

## Building placement

### Flow

1. Player selects a building type from the build menu ([ui.md](ui.md)) ->
   `InputMode::PlacingBuilding`, with the selected `building_id`.
2. Each frame, `pick_tile()` gives the hovered tile; compute the
   building's footprint rect `{tx, ty, tx+w, ty+h}` (from
   `buildings.json[building_id].footprint`).
3. Run the **placement legality check** (below) against the current world
   state. Render the highlight overlay ([rendering.md](rendering.md)):
   blue/valid or red/invalid per tile in the footprint.
4. Left-click pins the building and enters **confirm mode**: the building
   sprite replaces the green footprint.
5. In confirm mode, left-click confirms (issue a `PlaceBuildingCommand`:
   deduct cost, spawn the entity — see [entities.md](entities.md)) and
   **exits build mode**. Right-click goes back to placing the same building.

Steps 4-5 are confirmed from play of the original.

### Placement legality check (ported algorithm)

This reproduces the original's decoded placement-legality checks (fully
derived from RE analysis), restated as a clean function returning a typed
reason instead of a magic int written to a global field:

```cpp
enum class PlacementError {
    Ok,
    NoRailConnectivity,        // rail buildings need a rail connectivity bit
    CapacityExceeded,          // recipe input exceeds building capacity
    OverlapsBlockingEntity,    // tile occupied by a non-overlap-allowing entity
    TooManyBlockedNeighbors,   // too many impassable/occupied neighbor tiles
    CanalNotAdjacentToWater,   // canal buildings need adjacent navigable water
    OverlapsExistingFootprint, // AABB overlap with another entity's footprint
    SpecialAdjacencyFailed,    // building-category adjacency requirement not met
    TooCloseToSameType,        // minimum-spacing rule vs. same building type
    InvalidTerrain,            // tile's terrain/connectivity mask disallows this building
};

PlacementError check_placement(const World& world, const Building& b,
                                glm::ivec2 origin, int player_id);
```

High-level algorithm (per footprint tile `(tx,ty)` in
`[origin.x, origin.x+w) x [origin.y, origin.y+h)`), returning the **first**
failing check (matching the original's "return false with reason code"
short-circuit behavior):

1. **Terrain** (`InvalidTerrain`): the tile's connectivity mask must allow
   this building's terrain category, and pathway placements may only extend
   a network the tile already has a connectivity bit for (byte0=Trail,
   byte1=Road, byte2=Rail — see [world-and-maps.md](world-and-maps.md)'s
   connectivity mask). The clone derives this from `buildings.json.terrain`
   and the tile's terrain type.
2. **Entity overlap** (`OverlapsBlockingEntity` / `OverlapsExistingFootprint`):
   the tile must not fall inside another entity's footprint, unless that
   entity explicitly allows co-location. The clone gives each entity kind an
   `allows_overlap` flag, defaulting to `false`. **Dwellings are the
   exception**: a building may be placed over a dwelling, which destroys the
   dwelling at no extra cost (confirmed from play of the original; the game's
   `uist.mess.over` reads "Can't build on top of existing structures (except
   dwellings).").
3. **Rail connectivity** (`NoRailConnectivity`, rail buildings only): at
   least one footprint tile must have a rail connectivity bit set
   ([world-and-maps.md](world-and-maps.md)'s `rail` mask).
4. **Canal water adjacency** (`CanalNotAdjacentToWater`, canal-type
   buildings only): at least one footprint tile must be adjacent to a
   navigable-water tile.
5. **Blocked-neighbor count** (`TooManyBlockedNeighbors`): the original's
   primary blocked-neighbor check works as follows: across all footprint
   tiles, count tiles whose "primary direction" neighbor has
   connectivity-mask byte0 (Trail) `& 0xf == 2`; reject if that count is
   **> 1**. The clone's "at most one footprint-edge tile adjacent to a
   category-2 trail/road tile" check is a direct port of this part. **Gap**:
   there are *additional* fallback rejections (a second "diagonal-blocked"
   tile counter plus per-tile "corner flags", each compared against small
   constants) that could not be fully isolated arithmetically — the
   original's full `TooManyBlockedNeighbors` predicate is confirmed to be
   **stricter** than the primary check above, but the exact diagonal/corner
   thresholds are not known. See Open questions.
6. **Capacity check** (`CapacityExceeded`, recipe-producing buildings): the
   numerator is `data.bldg.<episode>.<recipe_id>.cost` (already extracted,
   known field). **Gap**: the denominator (a virtual call on an unidentified
   runtime object — likely a per-building or per-player "capacity" accessor)
   was not resolved, so the comparison `cost > capacity` cannot be ported.
   Until the denominator's source is found, this check has **no original
   behavior to replicate** for the clone — see Open questions.
7. **Footprint overlap with other entities** (`OverlapsExistingFootprint`):
   AABB-overlap test of the new footprint against existing entities' rects.
8. **Special-type adjacency** (`SpecialAdjacencyFailed`): RE analysis
   resolved that the original looks up `data.bldg.defa.<id>.type` and
   **every one of the 153 buildings** falls into one of four categories
   (`bpro`/`bdem`/`bdep`/`bres`) — this is a type-category branch that
   applies to *all* buildings, not a small ports/temples allowlist as
   earlier speculated. **Gap**: what each category-branch actually *checks*
   (the adjacency rule itself — e.g. what tile/entity a `bpro` building
   must be adjacent to) was not decoded; two type-tag globals that the
   dispatcher reads are zero-initialized and set at runtime, so dynamic
   analysis would be needed to pin them down. The clone can populate
   `buildings.json[id].type` (`bpro`/`bdem`/`bdep`/`bres`) from
   already-decoded data now, but `requires_adjacent_type`'s per-category
   *rule* remains undesigned pending that RE work — see Open questions.
9. **Minimum-spacing rule** (`TooCloseToSameType`): no footprint tile may be
   within Chebyshev distance 1 of an existing entity of the **same building
   type** (and, per the original, same area/region scope). This prevents
   e.g. two markets from being built adjacent to each other.

[ui.md](ui.md) maps each `PlacementError` to a player-facing tooltip string.

### Footprint "shape" (exclusion radius)

The original's hover-time check additionally supports **non-rectangular
"shapes"** for occupancy/exclusion-radius tests (a `shape_id` selects a
per-row horizontal-extent table — e.g. "no other market within N tiles in a
diamond pattern"). RE analysis extracted the 4 underlying
`(min_dx, max_dx)`-per-row tables (`shape_id` 4/6/8/10; `shape_id`
5/7/9/other = "no shape" = footprint-only), each following `(-(r), r-1)` per
row for an increasing per-row radius `r` (a diamond/circle, larger
`shape_id` = larger radius) — this part is concrete, real game data.

**Mapping** (from the RE recorded in
[construction-mode-plan.md](../implementation/construction-mode-plan.md)): only
markets have an exclusion shape. Trading Post = 4, Market = 6, Bazaar = 8,
Emporium = 10; every other building has none. The game code implements this.

## Pathway construction

### Flow (confirmed from play of the original)

1. Player selects a pathway type (Trail/Road/Rail/Canal) from the build menu.
2. Pathways are placed **point by point** (clicks, not a drag). A point cannot
   be placed where the placement is invalid, and the path is only drawn when
   the stretch is valid.
3. Right-click removes the last point. Right-click with no points placed
   cancels build mode.
4. Clicking the last point again enters **confirm mode**: the Confirm button
   appears with the price in parentheses.
5. In confirm mode, a left-click anywhere, or the Confirm button, builds the
   pathway. Right-click does nothing.
6. On commit, update the connectivity grid for every affected tile (both
   endpoints of each segment, per [world-and-maps.md](world-and-maps.md)'s
   "Building/extending a pathway segment" algorithm).
7. After building a pathway, build mode **stays active** for the same type.
   This is a deliberate UX choice for OpenTE (the project owner's), not a
   claim about the original. Buildings still exit build mode.

Canals follow the same flow as the other pathways.

### Placement feedback (decoded from the EXE)

The cursor highlights one tile, green where a click would be accepted and red
where it would not. A marker sprite (`m_ui` `cons/endp`) stands on each placed
point. With the canal tool, all ground too high for canals (alti 13 and up) is
highlighted red.

### Route, price and validity (decoded from the EXE)

Implemented in `game/src/world/pathway.cpp`; full rules are in the RE project's
`pathway-construction-re.md`.

- A stretch is routed by A* over cardinal steps, preferring turns, so diagonals
  are staircases. A very long stretch may stop short of the clicked tile.
- Water (terrain flag `0x40`) is crossed by a bridge of up to 9 tiles, created
  automatically. A waypoint cannot be placed on water, unsuitable terrain or a
  blocking building.
- Price per tile comes from the episode's `path.<type>` table by what is
  already on the tile; line ends cost half and bends 0.707.
- Dwellings do not block and are destroyed by the path.

Canals differ: they route in all 8 directions with no turn penalty (diagonal
costs 1.414 times a straight step), stay on ground no higher than alti 12, never
run along water, and reach the sea only at a suitably shaped coast (never a
river). They cross a trail, road or railway only where it meets them squarely:
a straight stretch cardinally, a staircase diagonally. Confirming a canal also
removes trees and other non-solid decoration on its tiles. Full rules:
`pathway-construction-re.md` "Canals" in the RE project.

## Sound feedback

Per [audio.md](audio.md), a "spend" sound cue plays on any successful
treasury debit (building purchase, pathway construction), played only for
the local human player's transactions (matches the original's behavior).

## Open questions / RE gaps

Most placement-legality internals are resolved at the RE level. The items
below are the **specific remaining RE gaps** (not design decisions) that
block a full port of `check_placement`; each is tracked in
[`implementation/spec-deviations.md`](../implementation/spec-deviations.md):

- **OPEN — `CapacityExceeded` denominator** (spec-deviations item 6): the
  numerator (`data.bldg.<episode>.<recipe_id>.cost`) is known, but the
  denominator is a virtual call on an unidentified runtime object. Without
  it, there is no original comparison to port — confirm via dynamic analysis
  whether this check ever actually fires in practice before deciding the
  clone's behavior (no-op vs. designing a "capacity" mechanic around `cost`).
- **OPEN — `TooManyBlockedNeighbors` additional checks**
  (spec-deviations item 1): the primary blocked-neighbor check is fully
  ported (step 5 above), but the original's full predicate also folds in a
  second "diagonal-blocked" counter and per-tile corner flags whose exact
  thresholds weren't isolated — the original is confirmed **stricter** than
  the primary-only port.
- **OPEN — `SpecialAdjacencyFailed` per-category rules**
  (spec-deviations item 7): `defa.type` ∈ {`bpro`,`bdem`,`bdep`,`bres`} is
  known for all 153 buildings, but what each category's adjacency check
  actually *requires* (the dispatch branches' effects, plus two
  runtime-initialized type-tag values) wasn't decoded —
  `requires_adjacent_type` has no rule to populate yet.
