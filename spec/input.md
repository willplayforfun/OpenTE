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

- **Pan**: the pan keys (continuous, while held), at the player's scroll speed:
  that many screen pixels a second across and half as many up and down, the
  same at every zoom (100 to 1500, default 800). Panning adjusts
  `Camera::world_pixel_offset` ([rendering.md](rendering.md)).
- **Edge scrolling**: the pointer within the outer 3 pixels of the window pans
  in that direction at the same speed, over the UI too. A corner pans both ways. It
  does not add to the pan keys, and stops while the window is not in use.
- **Dragging**: holding the middle button takes the map along with the pointer,
  starting anywhere, over the UI too.
- Neither works in the Region or Episode Map, or while a question is open.
- **Cursor lock**: an Interface option keeps the pointer inside the window while
  it has the input. Off by default.
- **Zoom**: mouse wheel adjusts `Camera::zoom`, clamped per config. The
  terrain under the cursor stays under the cursor.

## Keyboard

Game code asks `input::KeyBindings` (`game/src/input/key_bindings.*`) which
action a key stands for, and never names a key itself. A new shortcut is a new
`Action`, added before `QuickSave` in the enum, with its name, label and default
keys in `kActions`.

| Action | Default keys |
|---|---|
| `Back` | Esc |
| `Confirm` | Return, keypad Enter |
| `MerchantMenu`, `RouteMenu`, `BuildMenu`, `TechMenu` (the side panels) | E, R, B, T |
| `Pause` | Space |
| `TerrainView`, `RegionView`, `EpisodeView` | 1, 2, 3 |
| `PanLeft`, `PanRight`, `PanUp`, `PanDown` | arrows, A D W S |
| `ToggleLabels` (names over signposts and markets) | Shift+S |
| `ToggleMerchantNames` | Shift+M |
| `QuickSave` | Q |

A key press prefers the binding with the most modifiers that are all held; a
release ignores modifiers, so a panning key is let go of even if Shift went down
meanwhile.

Every action can be rebound, `Back` and `Confirm` included, on the Options
screen ([ui.md](ui.md) "Options"). Each has two slots for a key, with any of
Ctrl, Alt and Shift. Bindings are saved with the settings, by action name and
key name; an action the file does not mention gets its defaults, less any key
the file gives to another action. The developer-window key is not in the table
and cannot be bound.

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
2. Each frame, `pick_tile()` gives the hovered tile; the footprint follows it.
   A market also shows its radius and lights up the buildings inside.
3. The footprint turns red where the check below would refuse it. **This is an
   OpenTE addition**: the original keeps one colour and only checks on click.
4. Left-click runs the check. On failure the original's `uist.mess.*` text is
   shown; on success the building is pinned and its sprite replaces the
   footprint.
5. In confirm mode, left-click confirms (checked again, cost deducted, building
   spawned) and **exits build mode**. Right-click goes back to placing.

Steps 4-5 are confirmed from play of the original.

### Placement legality

Implemented in `game/src/world/placement.cpp`; the full decoded rules, reason
codes and commit effects are in the RE project's `building-placement-re.md`.
In short: enough money; every tile on buildable ground (nibble 4, 5, 6, 9, 10,
plus open sea for water buildings), clear of other buildings (dwellings
excepted); only depots touch pathways, and road/trail depots need their path
under every tile; ports need the right mix of land and water; market radii may
not overlap; every other building needs a market radius, with one of each depot
or demand building per market.

On confirm the ground under the building changes (page 9, or 10 for some
resource sites), dwellings and decoration under it are removed, and the cost is
paid. Starting money is the episode's `play` record; with no difficulty choice
yet, OpenTE uses medium.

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
- Water is crossed by a bridge of up to 9 tiles, created automatically. The
  span must include open sea (terrain page 2 without the water flag `0x40`) or
  an existing deck. Shore tiles (flag `0x40`) alone are not bridged, so a route
  goes round them. A waypoint cannot be placed on water, unsuitable terrain or a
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

### Which way a water building faces

A building that stands in water has no rotate control. It turns by itself: to a
side with open sea all along it (north, east, south, west, in that order), else
to a side with some, else, for a River Port, to the canal it stands along. The
pinned preview already shows the facing.

## Sound feedback

Per [audio.md](audio.md), a "spend" sound cue plays on any successful
treasury debit (building purchase, pathway construction), played only for
the local human player's transactions (matches the original's behavior).

## Open questions / RE gaps

Listed at the end of `building-placement-re.md`: the placing of episode-start
signposts. Market membership is in
[simulation.md](simulation.md).
