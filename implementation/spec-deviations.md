# Spec Deviations — Where the Spec is Under-Specified

This document tracks places where the OpenTE spec (`OpenTE/spec/`) settles
for "good enough," "approximation," or "tune via playtesting" instead of
exactly replicating the original game's behavior. Each item describes what
the spec currently says, what information would be needed to close the gap,
and a resolution status.

The clone should match the original exactly **to start** — these hedges need
a deliberate decision (port more precisely, or consciously accept the
deviation with a recorded reason), not a default "sufficient" left
unexamined.

## How to use this doc

For each open item, decide one of:

- **Port more precisely** — nail down the original's actual algorithm/values
  and update the spec.
- **Accept deviation, document why** — the difference is genuinely
  immaterial and the spec should say so explicitly.
- **Defer with a concrete trigger** — acceptable for now, but record what
  would make it worth revisiting.

---

## Tier 1 — Gameplay rules with a known (or partially known) original algorithm

These are the highest-priority items: the original's behavior is partially
characterized, but the spec uses a looser stand-in.

### 1. Red footprint while hovering (deliberate)

- The original draws one colour and only checks on click. OpenTE turns the
  footprint red on illegal spots, at the project owner's request.
- **Status**: **Accepted**.

### 2. Exclusion-radius shapes (building → shape mapping)

- **Spec**: [input.md](../spec/input.md) "Footprint 'shape' (exclusion
  radius)"
- **What the spec says**: The original's per-row exclusion-radius shape tables
  (diamond patterns with shape IDs 4/6/8/10) are concrete, recovered game
  data. The clone's `exclusion_shape` field is a **placeholder** because the
  mapping from building type to shape ID hasn't been recovered.
- **What's needed**: A complete `building_id` → `shape_id` mapping. The shape
  *data* exists; the missing piece is which building gets which shape.
- **Impact**: Without this, all buildings either share one exclusion shape or
  have none — mismatching the original's per-building exclusion zones.
- **Status**: **Resolved** — only markets have a shape (4/6/8/10 by tier);
  see [construction-mode-plan.md](construction-mode-plan.md), implemented in
  `data/types.h` and `render/area_overlay.cpp`.

### 3. Canal construction

- **Spec**: [input.md](../spec/input.md) "Pathway construction"
- **Done**: confirmed by the owner against the original (2026-12-26),
  along with road, rail and diagonal bridges and costs.
- **Status**: **Resolved** — prices are charged and `uist.mess.path` is shown.

### 4. Price-update formula inputs (`trend` / `N_i` / `RATIO`)

- **Spec**: [simulation.md](../spec/simulation.md) "Per-tick price update"
- **What the spec says**: The full `update_price()` formula is a direct port
  (sign-selection branch, constants, floor-snap — all confirmed). **Residual
  gap**: the formula takes three inputs whose *producers* are unidentified:
  - `trend` / `N_i` — a linked-list size that switches the formula between
    "normal tick" (random-walk + mean-reversion) and "decay toward BASE/2"
    modes. The clone defaults to `trend = 0` (always normal mode).
  - `RATIO`'s `arg` operand — passed alongside the tick counter.
- **What's needed**: Identification of what gameplay events
  populate/decrement `N_i` and what `arg` represents.
- **Impact**: Late-game economies may behave differently if `trend` should be
  nonzero in some conditions. The formula itself is correct; only its inputs
  are missing.
- **Status**: **Open** for the input producers.

### 5. Demand-tier formula inputs (`itra` / `ltra` / `mpri` / `popu`)

- **Spec**: [simulation.md](../spec/simulation.md) "Demand-tier
  (growth/decline) tracking"
- **What the spec says**: The demand-tier ratio formula
  (`compute_demand_ratio()` / `update_demand_tier()`) is a direct port. Four
  per-episode float fields (`itra`, `ltra`, `mpri`, `popu`) are decoded
  values with **no identified consumer** — they may be additional modifiers
  to the price/demand formulas that the clone is missing.
- **What's needed**: Identification of which game function reads these fields
  and how they influence the simulation. Even knowing which formula
  neighborhood they belong to would scope the work.
- **Impact**: `demand_tier` drives the growing/declining indicators shown to
  the player and feeds AI building-priority decisions. The formula is correct,
  but these orphan fields could represent a missing modifier.
- **Status**: **Open** — likely related to item 4's residual.

---

## Tier 2 — Placement/world rules where the spec designs around a gap

The original's full rules for these aren't recovered, so the spec substitutes
a clone-side design decision. Lower priority than Tier 1 (there's no known
algorithm being skipped), but still worth attention since some are core
"can I build here?" checks.

### 6. / 7. Capacity and adjacency checks — resolved

They were the money check and the market rules; see the RE project's
`building-placement-re.md`. Still missing from messages: their sounds, and
the original narrows them for the minimap. Still approximated: market membership (for "one per
market") counts any footprint tile in the radius.

### 8. Terrain band → terrain-type mapping

- **Spec**: [world-and-maps.md](../spec/world-and-maps.md) terrain section
- **Resolved (water)**: Water vs land is now keyed off the `mapp.terr`
  texture page (low nibble) rather than the band: page 1 = `deep` →
  `DeepWater`, page 2 = `seas` → `ShallowWater`. This was cross-referenced
  against the `terr/sets` palette slot order (slot 1=deep, 2=seas) and
  altitude data (every page-2 tile sits at water level), and it agrees with
  the renderer's own `texture_index <= 2` water test. The extractor now emits
  `ShallowWater` (`tools/extractor/maps/region.py` `_terrain_type_for_value`).
  This also fixed the spurious map-edge coastline: band-shifted shallow-water
  bytes (e.g. `0x22`) were previously classified `Buildable`, so the shore
  overlay's `terrain_at` self-gate didn't skip them and drew coast against
  their seas neighbors.
- **Still open (land split)**: Among land pages (3-13), the buildable vs
  impassable split is still a coarse band placeholder — the top band
  (high_nibble=6, bytes 96-102) is treated as impassable, everything else
  buildable. This hasn't been cross-referenced against the placement code's
  buildability allowlist.
- **Impact**: A wrong land split misclassifies buildability for high-band
  tiles; water classification is now believed correct.
- **Status**: **Partially resolved** — water done; land buildable/impassable
  split still a guess.

### 9. Pre-existing trail connectivity at map load

- **Spec**: [world-and-maps.md](../spec/world-and-maps.md) trail connectivity
  section
- **What the spec says**: The original pre-populates connectivity from
  explicit per-tile `path`/`brid` arrays in the map data (map-editor-authored
  pre-built roads/trails/bridges with connectivity masks). Tiles with no
  `path`/`brid` record get defaults (land networks unbuildable until a player
  builds, deep water freely navigable). The map data format for these arrays
  (`{x, y, flags}` records) is decoded.
- **What the spec is still missing**: nothing — the spec's connectivity
  section was rewritten (2026-07-02) to the decoded ground truth and the
  implemented `connectivity` RLE-grid schema.
- **Impact**: none remaining for load-time data. The bridge *visual* (a
  separate sprite pass) is now implemented too — see
  [bridge-plan.md](bridge-plan.md) WP4/WP5. Construction auto-bridging
  (WP3/WP6) is still open.
- **Status**: **Resolved** — extractor emits the grid (`mapp.path`
  overwrite + `mapp.brid` bytes-4/5 overwrite, matching the EXE loader at
  `0x461c8e`/`0x461dad`), `Region` loads it, Stage-D renders from it.

---

## Tier 3 — Architectural decisions with unconfirmed fidelity

These are framed in the spec as architectural decisions, but the
justification is asserted rather than confirmed.

### 10. Pathfinding edge-cost model

- **Spec**: [entities.md](../spec/entities.md) "Pathfinding" → "Cost"
- **What the spec says**: The original's A* pathfinder uses uniform cost
  (1000/tile, network-agnostic) — network choice doesn't bias route search.
  The `movement_costs` table (from `epis.<ep>.path`) is real, decoded data,
  but **what consumes it in the original is unidentified**. The clone uses
  `movement_costs` as A* edge costs, which is framed as an unconfirmed
  stand-in.
- **What's needed**: Find what game system actually reads the movement-costs
  data. It could be UI cost estimates, AI route scoring, or per-network
  speed — not routing.
- **Impact**: If the original routes uniformly, the clone's cost-biased A*
  produces different trade routes — merchants would prefer existing roads in
  the clone but not in the original. This is a gameplay-visible difference.
- **Note**: `movement_costs` is now known to be the construction price table
  (EXE `0x5469c0`); whether routing also reads it is unchecked.
- **Status**: **Open**.

### 11. Path-cache invalidation scope

- **Spec**: [entities.md](../spec/entities.md) "Path following" →
  "Implementation notes"
- **What the spec says**: Whether the original re-paths *every* merchant on
  any connectivity change, or only merchants whose route passes near the
  change, is unknown. The clone invalidates all cached paths on any change.
- **What's needed**: Find the invalidation call site near the pathway-commit
  code and check whether it iterates all merchants or uses a spatial filter.
- **Impact**: Could cause visible all-merchant pathing hitches the original
  may not exhibit. This is about player-visible feel, not just performance.
- **Status**: **Open**.

---

## Tier 4 — Tuning constants and formula simplifications

Minor coefficients where the simplification is small in scope. Included for
completeness but lower priority than Tiers 1-3.

### 12. Economy formula minor residuals

- **`R = 0.5` hardcode**: The price-update formula uses this as a flat
  constant. There may be a second additive/multiplicative term the clone is
  missing.
- **Stock-arbitrage transfer rule**: How the original balances stock between
  connected markets is unknown. The clone uses a placeholder "equal split."
- **Demand `weight` scaling**: How the per-commodity `weight` field
  (1 for staples, 2-15 for luxuries) factors into consumption accumulation
  is a clean-room guess.
- **What's needed**: All three are in the same code neighborhood as items
  4/5 and may share a root cause. Lowest priority — resolve after 4/5.
- **Status**: **Open** (except `SIM_HZ`, which is resolved as exactly 2).

### 13. Opponent AI decision logic

- **Spec**: [opponent-ai.md](../spec/opponent-ai.md), entire document
- **What the spec says**: The AI's main decision loop is partially decoded:
  the merchant arrival/order-completion state machine and a 1000-tick
  idle-merchant check are ported. The core "what to build/research/trade
  next" strategy dispatcher is located but undecoded — a specific, bounded
  gap (named functions and fields), not "the whole subsystem is unknown."
- **Design decision**: The clone exposes a per-AI-player `ai_mode` setting:
  - `ai_mode: classic` — faithful port, once the remaining functions are
    decoded. Falls back to `modern` until then.
  - `ai_mode: modern` — the clean-room design in
    [opponent-ai.md](../spec/opponent-ai.md), kept as a permanent,
    independently-developed alternative.
- **What's needed**: Full decode of the strategy dispatcher functions to
  make `ai_mode: classic` possible.
- **Impact**: `ai_mode: modern` proceeds independently regardless. This
  only blocks `classic` mode.
- **Status**: **Open**.

---

## Deliberate deviations

Choices made by the project owner; do not "fix" these.

- **Build mode stays active after building a pathway** (2026-12-24), for
  better UX. See [input.md](../spec/input.md) "Pathway construction".
- **Large numbers have thousands separators** (2026-12-26): treasury, costs
  and the rank score read "1,000,000" where the original prints bare digits
  (`game/src/ui/number_format.h`).
- **The UI scales to other window sizes** (2026-12-26); the original is laid
  out for a fixed 1024×768 screen, and OpenTE matches it at that size. The HUD,
  panels and on-screen text (not the map) are scaled by a factor the player
  picks (1-4, default 1; in the dev menu until there is a settings menu),
  reduced to a fraction if needed to keep a 1024×768 canvas, and leftover space is filled by repeating a band of each background
  (`game/src/ui/scaling.h`). The construction list grows taller. The window
  cannot be made smaller than 1024×768. The main menu is unchanged (stretched
  to fit, with letterboxing). The Episode Map is treated the same way, whatever
  UI scale is picked. On the Region Map the background and the map grow together,
  keeping the art's shape, with black bars around them; the keys stay in the
  corners at the UI scale.

---

## Escape and windows

Choices made by the project owner; do not "fix" these.

- Escape, one step per press. Terrain view: leaves construction placement, then
  closes the side menu, then the newest signpost window, then returns to the
  main menu. Region and Episode Map: closes a signpost window, else returns to
  the terrain view. Main menu: opens the quit confirmation; Escape cancels it.
- The quit confirmation is always shown (Escape and the Quit button). The
  original skips it when no game would be lost.
- Signpost windows close when the view or region changes. In the original they
  stay up until closed.

---

## Gaps in the Region Map and Episode Map

See `documentation/map-views-re.md` in the RE project. Missing because the
systems behind them don't exist yet: the Episode Map's score rows and
"Scores as of [date]" line; market name labels; the right-click building windows;
the two view sounds. For Escape in them, see "Escape and windows".

---

## Signpost labels and zoom

The original terrain view does not zoom. OpenTE keeps the gap between a
signpost's name and the top of its sprite the same at every camera zoom.

---

## Resolved

_(none yet — items will be moved here with their resolution rationale)_
