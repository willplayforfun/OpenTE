# Implementation Roadmap

This document covers **implementation order, milestones, and
intermediate/temporary state** for OpenTE. It does not describe target
architecture or final behavior — that's the [`OpenTE/spec/`](../spec/)
directory. Update this doc as stages complete; it's the shared
session-to-session handoff for "what's next" on the OpenTE side (parallel
to the RE-side roadmap for context).

## Handoff (2026-12-28)

**Merchants:** stages 1 to 6 of [merchants-plan.md](merchants-plan.md) are
built, and the owner has checked trading, the route editor and the depot search
in the game. What remains is in that plan's "Later"; the next step is not yet
chosen.

**Game data:** when the game reports a `format_version` mismatch, run the
extractor again.

**Rule (project owner):** never assume how a feature works. OpenTE must match
the original 100%. Get behaviour from data, disassembly, game text or the
owner, and ask before implementing anything not established. Existing spec
text has contained invented rules.

**Game flow** is done: New Game screens, Resume, clock and calendar, saving,
scoring (`sim/score.*`, Episode Map score rows), the Game Over and High Scores
screen and Continue Game ([game-flow-plan.md](game-flow-plan.md)). The owner has
not yet checked scoring or the High Scores screen. The score table sits behind
`core::HighScoreService`, so an online leaderboard can replace the local one.
Game state lives in `sim::GameSession`; its `advance` is the tick loop.

**Ownership flags** are in (headquarters and workshops, `MapRenderer::render_flags`;
sources in the RE project's `flags-re.md`). Workshop flags wave while the
workshop is producing.

**Starting buildings** (`sim/starting_buildings.*`, see
[world-and-maps.md](../spec/world-and-maps.md) "Starting buildings"): each game
starts with its farms, mines, workshops, demand buildings and dwellings, and free
technologies add theirs as they arrive. The dev tools can still spawn resource
buildings.

**Advances** (`sim/advances.*`, see [simulation.md](../spec/simulation.md) and
[ui.md](../spec/ui.md) "Advances"): panel, pop-up, messages and build-menu lock
are in; the owner has checked the pop-up (the dev tools can show any
advance's), not yet the panel's last fixes or its hover hints. Missing:
computer families as buyers. `ep02.twhe` never arrives (its prerequisite is not
in the episode).

**Stage 4** (economy simulation) is built. Done: the data
(`tables/config.json`, building `demand_units`, historical and random events,
population thresholds, window text from `Ini/`, farm and mine animation frames
and scripts), and markets (`sim/market.*`, `sim/economy.*`): membership, goods
following the advances, building demand, obsolete goods, prices, resource
buildings, workshops, the buyers' and sellers' queues and population; market
names with their map labels; and the market window with upgrades, the farm and
mine window and animation, the workshop window with line controls and purchase,
and the demand window (`gameplay/*_window.*`). Outdated goods, accumulated
demand, the merchants' effects on a market and the events (`sim/events.*`, with
messages and icons) are in too. The owner has tried the market, farm and demand
windows; the simulation as a whole has not been checked in play.

[simulation.md](../spec/simulation.md) has the rules; settle any point it marks
**Open** before implementing that point.

**Region Map and Episode Map** (keys 2 and 3, bottom-bar buttons) are
implemented and checked by the owner; see [ui.md](../spec/ui.md) "Map views".
Left to do, each waiting on a feature that doesn't exist yet or on decoding:

- Right-click detail windows for buildings (markets open already).
- Pressed-state text offset on the Episode Map's region names.

**Signposts** are drawn in the terrain view, and clicking one there (either
button), or right-clicking it on the Region Map, opens its window
(`gameplay/signpost_window.*`; layout in the
RE project's `map-views-re.md`). The window can be dragged by anything but its buttons (the original's grab area
is not established). Escape and the quit confirmation are described in
`spec-deviations.md`.
Placement refuses any building on a signpost (`over`) and a market or depot
beside one (`cbns`), and pathways only cross a signpost of their own network
(`0x521650`, the same rule as depots). The destination's name is drawn over each
signpost; Shift-S hides it. The owner has checked the names (position, zoom,
hiding) and the window; Escape handling and the signpost placement and pathway
rules are not yet confirmed. The window shows bandit presence and force.

**Bandit encounters** are in ([combat-plan.md](combat-plan.md)): signpost
forces, the rules, the encounter window, patrols and raids. Checked by
`tests/combat_test.cpp`; the owner has checked the encounter window in game.

**Preferences** (`sim/preferences.h`: combat, random events, historical events)
belong to each game and are saved with it. They are chosen on the family screen
of New Game; the developer menu changes them in the game being played.

**Options** (`core/settings.*`, `ui/options_menu.*`, [ui.md](../spec/ui.md)
"Options") are the player's own, apply to every game and are kept in
`settings.json`. The owner asked for changes to the first version of the screen
and has not yet confirmed the revised one; rebinding, the saved settings and the
route and merchant toggles are untried in play and have no tests. Add further
settings as they are wanted: a row in `OptionsMenu::show`, a field in
`UserSettings` and its line in `settings.cpp`.

**Game play tips** (`gameplay/tips.*`, [ui.md](../spec/ui.md) "Game play tips")
are in, following the Options screen's setting. The owner has not yet tried
them. Open: goods of an advance that must be bought arrive on purchase, while
their announcement comes when the advance goes on sale (the RE project's
`hints-re.md`).

**Stages 2 and 3** (building and pathway placement) are implemented:
legality, confirm flow, spawning, ground change, costs and starting money.
Pathway rules were confirmed by the owner, who has also tested building
placement and its messages in game.

Deliberate deviations: build mode stays active after a pathway; the building
footprint turns red on illegal spots.

Each episode has one difficulty, so there is no choice of it. 11 buildings have
no sprite because the original has no art for them and no game can show them:
the `mon1`/`mon2` markets and `mon2` caravansary (no map uses either set) and
the `eur3`/`eur4` school (no episode on those maps has the advance that brings
schools).

Build and run: VS Code tasks in `.vscode/tasks.json` (Windows, Linux).
They need the `VCPKG_ROOT` environment variable to point at vcpkg. From a
terminal on Linux, use the `linux-ninja` preset
(`cmake --build game/build/linux-ninja`).

### Tests

The tests run the simulation without a window. They are not part of a normal
build, and need extracted game data. In `game/`, after configuring:

```
cmake --build --preset windows-x64-release --target tests
ctest --preset windows-x64-release
```

On Linux and macOS use the `linux-ninja` and `macos-ninja` presets. They all run
at once and take about a minute and a half in a release build.

| Test | Checks |
|---|---|
| `save_test` | a loaded game carries on exactly like the one saved, in every episode; save upgrades; the save folder; gaining abilities |
| `events_test` | every type of event starts, does its part and ends; events over 120 years; events turned off |
| `combat_test` | the combat rules; encounters in a running game, with combat on and off |
| `market_test` | outdated goods; the demand a good gathers over time |
| `score_test` | which sales count; scores and the end of an episode; the High Scores table; bought units keeping their region |

They look for the data in the `game_data` folder beside the built game. If it is
elsewhere, configure with `-DOPENTE_TEST_DATA=<path>`.

`tests/support.h` has what they share. A new test is one more `opente_test(...)`
line in `CMakeLists.txt`.

## Status

- **Phase 1 (toolchain spike) — DONE.** Verified end-to-end: extractor reads
  the user's Trade Empires install, extracts a sprite + the `comm` table to
  `game_data/`, and the SDL2 game loads `manifest.json`, renders the sprite,
  and responds to arrow keys/clicks/Escape. See
  `OpenTE/game/`, `OpenTE/tools/`, `.github/workflows/{ci,release}.yml`.
- **Phase 2 (full spec) — DONE.** [`OpenTE/spec/`](../spec/) covers
  rendering, audio, input, ui, data-model, world-and-maps, simulation,
  entities, opponent-ai, and modding.
- **Phase 3 (this doc) — IN PROGRESS.**
- **Phase 4 (multiplayer) — NOT STARTED, deliberately deferred.** A design
  sketch lives in [multiplayer-plans.md](multiplayer-plans.md), but
  multiplayer should only be addressed **after Stages 1-8 below are complete
  and the base single-player game is successfully cloned and playable**.
  Multiplayer adds a client/server split across most systems in the spec;
  building it against a still-changing single-player target would mean
  redoing that work repeatedly.

## CI / build pipeline notes

- `.github/workflows/{ci,release}.yml` build the Windows target with the
  `Visual Studio 17 2022` CMake generator on `windows-2022` runners. This is
  pinned (not `windows-latest`) because GitHub's `windows-latest` image has
  rolled forward to a version where CMake's VS-generator detection fails
  ("could not find any instance of Visual Studio"). Revisit the pin if/when
  GitHub's newer Windows images reliably support this generator again.
- **Future idea**: it would be nice to have a non-Microsoft build pipeline
  option (e.g. MinGW-w64 + Ninja, via `msys2/setup-msys2` or cross-compiling
  from `ubuntu-latest`) so the Windows build doesn't depend on MSVC/Visual
  Studio at all. Tradeoff: vcpkg's `x64-mingw-*` triplets generally lack a
  prebuilt binary cache, so SDL2/SDL2_image/nlohmann-json would build from
  source on cache misses, increasing CI time. Not pursued yet — current
  pin to `windows-2022` is sufficient for now.

## Guiding principle: vertical slices

Each stage should produce a **playable (if minimal) end-to-end loop**, not a
horizontal layer (e.g. "all data loading" then "all rendering" then "all
sim"). This keeps every stage demoable and surfaces integration problems
(data schema gaps, performance, UX) early. Stages below are ordered so each
builds directly on the previous stage's vertical slice.

## Stage 1 — One region, static world, full extraction

**Goal**: walk around a real, fully-rendered map with no simulation yet.

- Extend the extractor (`tools/extractor/`) to:
  - Extract **all** `data.{}` tables per [data-model.md](../spec/data-model.md)
    (`commodities.json`, `buildings.json`, `transporters.json`, etc.) —
    most table extractors already exist as standalone RE scripts
    and need porting (already done for `comm` in the spike; port `bldg`,
    `tran`, `band`, `guar`, `tech`/`epis.tech`, `abil`, `epis`, `even`).
  - Extract **one map** (`Maps/ep01 China.{}` is a good first target — it's
    the file already used to validate the `elem`/`mapp` decoders) to
    `game_data/maps/ep01_china.json` per
    [world-and-maps.md](../spec/world-and-maps.md). Terrain-band ->
    terrain-type mapping can be a coarse placeholder (see spec Open
    questions) — a wrong-but-stable mapping is fine for this stage.
  - Extract building sprites for at least the buildings placed on that map
    (`bldg.{}`, per-culture-set lookup).
- Game side (`game/src/`):
  - `data::DataRegistry::load()` per [data-model.md](../spec/data-model.md)
    — typed structs + `from_json` for each table.
  - `world::World`/`Region` per [world-and-maps.md](../spec/world-and-maps.md),
    loading the one map.
  - Isometric rendering of terrain + decorations + placed buildings (static,
    no animation yet) per [rendering.md](../spec/rendering.md). Camera
    pan/zoom from [input.md](../spec/input.md).

**Exit criteria**: launch the game, see the China map's terrain and starting
buildings rendered isometrically, pan/zoom around it.

## Stage 2 — Building placement (no economy yet) — DONE

Legality, hover highlights, confirm flow, spawning, ground change, costs,
starting money, market radius highlights and on-screen messages. The rules are
in [input.md](../spec/input.md) and the RE project's
`building-placement-re.md`; the owner has tested it in game.


## Stage 3 — Pathways & connectivity — DONE

Trail, road, rail and canal construction with the original's route, legality,
price and auto-bridging; all four networks and bridges render. See
[input.md](../spec/input.md) "Pathway construction", `trail-rendering-plan.md`
and `bridge-plan.md`.

## Stage 4 — Economy simulation (single market)

**Goal**: a market with houses and producers behaves as
[simulation.md](../spec/simulation.md) says.

- Implement the fixed-tick simulation loop ([overview.md](../spec/overview.md)).
- Extractor: add what the rules need and `game_data` lacks (building `dema`,
  event records and episode event lists, ability bonuses, `game` constants), and
  rename the misleading keys listed in [data-model.md](../spec/data-model.md)
  (`weight`/`amount`, `outputs.amount`, `superseded_by`, `removed`).
- Implement `MarketGood`, building demand, the two queues, matching and the
  price update. The constants are game data, not tuning values.
- Implement workshops, resource buildings and population.
- UI: market window ([ui.md](../spec/ui.md)) showing live prices for one market.

**Exit criteria**: with houses and a producer in one market, the price of an
unoffered good climbs, the price of a piled-up good falls no lower than half its
base, and dwellings appear or disappear at the population check.

## Stage 5 — Merchants, transporters, pathfinding

**Goal**: a merchant moves goods between two markets along built pathways.
The staged plan is [merchants-plan.md](merchants-plan.md); it supersedes the
bullets below.

- Implement A* pathfinding over the connectivity grid
  ([entities.md](../spec/entities.md)).
- Implement `MerchantState`/`TradeOrder`/cargo, manually-issued orders first
  (player clicks a merchant, picks "go here, buy/sell X" — a debug/manual
  UI is fine before AI exists).
- Animation state machine ([rendering.md](../spec/rendering.md)) for
  walking/idle merchant sprites.

**Exit criteria**: manually order a merchant to travel to another market,
buy a commodity, return, sell it — observe the home market's price
react.

## Stage 6 — Technology, episodes, events

- ~~Advances UI + unlock-gating of build menu~~ done early.
- Episode definition loading (`episodes.json`), episode-end condition.
- A small set of scripted/random events with real `EventEffect`
  implementations (start with 2-3, e.g. a price-shock event and a
  population-growth event — easy to validate, exercises the
  `EventEffectRegistry` extension point from
  [modding.md](../spec/modding.md)).

## Stage 7 — Opponent AI

The staged plan is [opponent-ai-plan.md](opponent-ai-plan.md).

- [opponent-ai.md](../spec/opponent-ai.md), "Build order": a command interface
  shared with future multiplayer, several families in the simulation, family
  setup on the selection screen, then the Modern AI and last the Classic AI.
- The Modern AI is a clean design, so expect significant iteration; judge it with
  headless games.

## Stage 8 — Save/load, audio, polish

- Saving and loading ([world-and-maps.md](../spec/world-and-maps.md) "Save
  format"). **Done**: Save and Load screens, quick save (`Q`), autosave.
- Audio extraction + playback ([audio.md](../spec/audio.md)). **Done** for
  menu and region music, interface cues and buttons. Still silent
  ([audio.md](../spec/audio.md) "Cues and hooks"): sliders, which wait for that
  widget. Market ambience is in (2026-12-30), not yet heard by the owner.
- ~~Options screen, saved settings and key rebinding~~ **Done**
  ([ui.md](../spec/ui.md) "Options").
- ~~UI sprite extraction and multi-region/multi-episode support~~ **Done**.
- Sprite atlas packing for performance ([rendering.md](../spec/rendering.md)).

## Temporary/placeholder inventory

Track every "this is a stand-in, replace later" decision here so it doesn't
get lost. Update this list as placeholders are resolved (move resolved
items to a "Resolved" section with the stage that fixed them, or just
delete them — git history retains the record).

| Placeholder | Introduced in | Real implementation tracked by |
|---|---|---|
| ~~Road/trail tiles use flat debug overlay, not real connection-sprite variants~~ **RESOLVED** — Stage D network decal pass fully implemented: `TileConnectivity` struct, three LUT arrays (`kTrailLUT`/`kCanalLUT`/`kRailLUT`), per-culture network atlases (`terrain.<c>.trail1`/`trail2`/`canal`/`rail`) extracted and loaded, `render_network_decal()` / `draw_network_conn()` in `terrain_renderer.cpp`. Construction-mode preview uses `render_preview_path()` (rasterizes segments on-the-fly, no Region mutation). | Stage 3 | [rendering.md](../spec/rendering.md) |
| No computer families or their merchants | Stage 5 | [opponent-ai.md](../spec/opponent-ai.md) |
| "Learn to Play" hidden on the main menu: there is no tutorial | Main menu | `ui/main_menu_scene.cpp` |
| Shore-overlay UV mapping (`kShoreUvIndex` cell -> diamond-quad UV rect) is a documented square-to-diamond approximation pending visual validation against the original; edge-blend (`tran` atlas, Stage B) per-direction corner rotation (`kEdgeBlendK`) is now derived from `0x42acf0`'s disassembly but the vertex-to-screen-corner and array-slot-to-direction conventions are assumed, not confirmed -- pending visual validation; ~~"decal" pass (Stage D) deferred indefinitely pending Stage 3 pathway rendering~~ **Stage D DONE** (see row above) | Stage 1 (terrain-blending-plan.md Stages A-C/D/E done) | [rendering.md](../spec/rendering.md#texture-edge-blending-and-shore-overlays), [terrain-blending-plan.md](terrain-blending-plan.md) |

**Note (2026-06-11):** Stage 1's map extraction and Stage 4's
economy/production work can use real decoded data: `episodes.json.demand` (per-building commodity demand),
`episodes.json.path_prices` (the price of laying each pathway type), and
`transporters.json.by_episode.<ep>` (per-episode transporter
speed/capacity/network-access) are all resolved — see
[data-model.md](../spec/data-model.md)'s Table catalog. Terrain-band ->
terrain-type mapping remains open.
