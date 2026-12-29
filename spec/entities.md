# Entities

This document specifies the clone's entity model: entity types, the update
loop, pathfinding, and merchant/market state. The original's entity system is a deep C++ class hierarchy
(`SilkRoadEntity` -> `Entity`, with `Market`/`Character`/`Player`/
`Signpost`/buildings as concrete types, each with a per-tick `Update`
virtual). The clone reproduces the **set of entity kinds and their per-tick
behaviors** (since that's what defines gameplay) without a class hierarchy.

## Design: no common entity type

Each kind of thing is a plain struct, kept by whatever works with it:

| Thing | Struct | Kept by |
|---|---|---|
| A building on the map | `world::PlacedBuilding` | `world::Region` |
| A market, and what its buildings make and hold | `sim::Market`, `sim::Member` | `sim::Economy` |
| A merchant | `sim::Merchant` | `sim::GameSession` |
| A family | `sim::Player` | `sim::GameSession` |
| A signpost | `world::SpecialPoint` | `world::Region` |

`GameSession::step` runs a tick: the advances, then every market, then each
merchant's orders and travel. A new kind of thing gets its own struct and its
own place in that order.

## Entity kinds

### Buildings

- **Production buildings** (`bres`/`bpro`/`bdem` per the original's `bldg`
  type taxonomy, carried into `buildings.json`'s `type`): run the
  production-cycle logic from [simulation.md](simulation.md).
- **Markets/depots** (`mark`/`bdep`): own one `MarketGood` per tracked
  commodity (the original's `mark.inve` table — 11 commodities observed in
  one save) and serve as the economy's per-region price/stock anchors. A
  market additionally has dwellings (they drive demand, see
  simulation.md) and a display name (city name, from
  [world-and-maps.md](world-and-maps.md)'s `cities`).
- **Footprint occupancy**: a building occupies the tile rect
  `{x, y, x+footprint.width, y+footprint.height}` (origin = `position`,
  rotation currently does not swap width/height — if the original supports
  rotated non-square footprints, that's an Open question).

### Transporters & Merchants

The original distinguishes the *vehicle type* (`tran.<id>` — Camel, Wagon,
Galley, ...) from the *merchant* riding it (`char` entities with a `spec`
referencing a `tran` id, a `name` from the episode's merchant roster, and an
`abil` ability index). The clone keeps both in one struct, `sim::Merchant`,
since they're always 1:1 at runtime (a merchant *is* its vehicle).

Merchants follow named routes of stops, each with a market, a transporter,
target cargo and guards; see
[merchants-plan.md](../implementation/merchants-plan.md) and
[simulation.md](simulation.md) "Merchants".

**Gaining abilities.** Each time a merchant is paid, its net earnings since it
was hired (purchases, guards and transporters count against them; resetting the
earnings readout does not) are compared with the episode's threshold for its
next ability. It can have four, the one it was hired with included, and an
episode without a list of abilities grants none. Two of the listed abilities it
lacks are drawn at random and the player picks one; the game stands still until
then. A single remaining one is given at once, with a message. A computer
family's merchant takes the better ranked.

### Signposts, Beacons, Special Resources

- **Signposts** link two regions: each names a `mate` signpost in the other.
  They are one-tile solid objects, drawn with the destination's name above, and
  clicking one opens a window that can switch to that region. Pathways
  cross a signpost only on its own network, and markets and depots keep a tile
  clear of it. See `map-views-re.md` in the RE project.
- **Beacons** (city-name labels) are part of [world-and-maps.md](world-and-maps.md)'s
  `cities` and don't need a separate runtime entity beyond the market
  building they label.
- **Special resources** (`sipo`/`ghos` in the original — unique
  per-scenario production sites like a Lapis Lazuli deposit) are not built yet:
  a fixed-position entity that produces a specific commodity at a fixed rate,
  optionally gated on a researched technology (`tech` field, `0`/absent = always
  available).

## Pathfinding

Building on [world-and-maps.md](world-and-maps.md)'s connectivity grid:

### Algorithm

Standard **A\*** over the tile grid, one search per (network type, start,
goal) request:

The search type is chosen by the transporter's `path_type`. Speeds and
`path_prices` (the price of *laying* a path) do not affect the route.

- **Off-road (`none`)**: 8 neighbours. Terrain pages 4, 5, 6, 9 and 10 are
  walkable; a river tile (terrain bit `0x40`) is not if a cardinal neighbour is
  page 2; other tiles can only be entered along a trail or road link.
- **Trail / road / rail**: cardinal links only. Trail transporters also use
  roads.
- **Canal**: 8 neighbours along canals, shallow water and rivers.
- **Deep**: 8 neighbours onto water pages 1 and 2, or the goal tile.

Step costs:

- **Off-road**: first step 0. A cardinal step from a road or trail tile that
  goes straight or turns 90 degrees costs 707 (road) or 1414 (trail only). Any
  other cardinal step costs 3000, a diagonal 4500. Triple it if a building
  stands on the tile being left.
- **Trail / road / rail**: first step 0, straight 1000, 90-degree turn 707.
- **Canal / deep**: cardinal 1000, diagonal 1414.

**Heuristic**: `max(|dx|, |dy|) * 1000`.

### Implementation notes

- Use a standard binary-heap open-set; for a 128x128 grid this is fast
  enough without spatial partitioning.
- Cache/reuse paths: if a merchant's destination market hasn't changed and
  the connectivity grid hasn't changed since the last computation, don't
  recompute. Invalidate cached paths for all merchants when a pathway
  segment is built/removed anywhere on the map.

  **OPEN RE GAP**
  ([`implementation/spec-deviations.md`](../implementation/spec-deviations.md)
  item 11): this "any connectivity change invalidates all paths" rule is a
  clone-side implementation detail with no original counterpart investigated
  — whether the original re-routes every merchant on the map when *any*
  player builds a pathway segment anywhere (producing a visible
  all-merchants-re-path "hitch"), or only merchants whose route passes near
  the change, is **not known**. This isn't framed as "acceptable for the
  spike, refine if profiling shows it matters" — it's an open question about
  whether the clone's behavior is even *correct* relative to the original's
  player-visible feel, independent of performance. If profiling or
  playtesting suggests a visible difference, narrowing to bounding-box
  invalidation is the candidate fix, but confirming the original's actual
  behavior (if recoverable) should come first.
- Path-following: each tick, move a merchant `speed * dt` (tile-space)
  toward `path[path_index]`; on arrival within epsilon, advance
  `path_index`. At the final waypoint the merchant steps into the market and
  trades there (see [simulation.md](simulation.md) "Merchants").

## Open questions / RE gaps

- **Rotated non-square footprints**: whether a building's footprint
  `(width, height)` swaps under rotation isn't confirmed from RE. Default
  to "footprint dimensions are as-stored regardless of rotation" (i.e.
  rotation is purely visual) until shown otherwise.
- ~~**Per-transporter network access**~~ **Resolved** (see `transporters.json`): each
  transporter's `by_episode.<ep>.speed` map in `transporters.json` gives a
  speed per network type, with `0` meaning "cannot use this network" — e.g.
  Camel (`came`) has nonzero `none`/`road`/`trai`/`dese` but `0` for
  `cana`/`deep`/`rail`; Galley (`galy`) has nonzero `cana`/`deep` only. No
  `depot_class`-based heuristic is needed; use the per-episode speed map
  directly.
- ~~**`char.abil` value 132**~~ **Resolved** — the live save-game field
  `enti.char.abil` IS a bitmask over the 13-ability set (e.g. 132 = bits
  2+7 = abilities 2 and 7). This is distinct from the static roster field
  `epis.<ep>.merc.<i>.abil` (a single ability index 0-12, the "advertised"
  ability at hire). `sim::Merchant::abilities` is such a bitmask, set at hire
  from the roster's single ability.
