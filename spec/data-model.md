# Data Model

This document specifies the **`game_data/` directory** — the contract
between the extractor (`OpenTE/tools/extractor`) and the game
(`OpenTE/game`). It covers the manifest format, JSON table schemas, sprite
asset conventions, ID/reference conventions, and the loader design on the
C++ side. This is also the **modder's primary reference**: every file here
is plain JSON/PNG that a mod overlay can replace or extend (see
[modding.md](modding.md)).

## Directory layout

```
game_data/
  manifest.json
  sprites/
    <sprite-id>.png            # one PNG per extracted sprite (RGBA8888)
  tables/
    commodities.json
    buildings.json
    transporters.json
    bandits.json
    guards.json
    technologies.json
    abilities.json
    episodes.json
    events.json
    ... one file per top-level table (see "Table catalog" below)
  maps/
    <map-id>.json               # see world-and-maps.md
```

All paths inside JSON files are **relative to `game_data/`** (e.g.
`"sprite": "sprites/bldg.cher.cbaz.png"`), so the whole directory can be
relocated or layered with mod overlays without rewriting paths.

## Launch configuration: locating `game_data/`

*Not built yet: the game only looks for a `game_data` folder next to the
executable, in its parent and in the working directory, and shows an error if
none loads. `OpenTE.ini` and the folder picker below are the design.*

The game looks for `game_data/` in this order:

1. **`OpenTE.ini`**, next to the game executable, if present:
   ```ini
   [paths]
   game_data = D:\Games\TradeEmpiresClone\game_data
   ```
   A relative path is resolved relative to the executable's directory.
2. Otherwise, `./game_data` next to the executable (the extractor's default
   output location).

A candidate directory is **valid** if it contains a `manifest.json` whose
`format_version` matches `GAME_DATA_FORMAT_VERSION` (the version the running
binary was built for). If neither candidate is valid, the game shows the
"`game_data/` not found" dialog described in
[ui.md](ui.md#startup-flow--dialogs), which lets the player pick a
directory or exit. A directory picked this way is validated the same way
and, if valid, written back to `OpenTE.ini` (creating the file if it doesn't
exist) so subsequent launches skip the dialog.

`OpenTE.ini` is plain INI (one `[paths]` section, one `game_data` key for
the spike) — no need for a full config system; if more launch-time settings
emerge later, add keys/sections to the same file rather than introducing a
second config file.

## `manifest.json`

```json
{
  "format_version": 10,
  "generated_by": "opente-extract 0.1.0",
  "source_game_version": "...",
  "sprites": [
    { "id": "bldg.cher.cbaz", "path": "sprites/bldg.cher.cbaz.png", "width": 121, "height": 78 }
  ],
  "tables": [
    { "id": "commodities", "path": "tables/commodities.json" }
  ],
  "audio": [
    { "id": "soun.inte.text", "file": "audio/soun.inte.text.wav", "kind": "sound" }
  ]
}
```

- **`format_version`** — an integer, bumped on any breaking change to the
  `game_data/` schema. The game checks this at startup against the schema
  version it was built for and refuses to load (with a clear error message
  prompting a re-extraction) on mismatch. Loader code should be a single
  `assert manifest.format_version == GAME_DATA_FORMAT_VERSION` near the top
  of data loading — no silent fallback/migration logic for the spike; add a
  migration path only once there's a real installed base to support.
- **`sprites`** / **`tables`** are *indexes* — they let the game discover
  what's available without hardcoding filenames, and let a mod overlay add
  brand-new sprites/tables (e.g. a new commodity icon) that the base game
  doesn't know about by ID but generic systems (inventory icons, etc.) can
  still enumerate.
- **`audio`** indexes the sound and music clips ([audio.md](audio.md)).
- The manifest does **not** need to enumerate every map; maps are discovered
  by scanning `maps/*.json` (see [world-and-maps.md](world-and-maps.md)).

## ID conventions

- IDs are lowercase strings using the original 4-letter codes, optionally
  dotted for namespacing: `comm.brsw`, `bldg.eur1.mill`, `epis.ep03.tech.pric`.
- IDs are **never** array indices. Tables are JSON objects keyed by ID
  (`{"brsw": {...}, "ambe": {...}}`), not arrays — this lets a mod add a new
  key without disturbing existing ones and makes "does X exist" an O(1)
  lookup.
- Cross-references between tables (e.g. a building's recipe input
  commodities) are stored as ID strings, resolved lazily by the loader (see
  "Loader design" below). A reference to a nonexistent ID is a load-time
  error (fail fast), except where the schema explicitly allows `null`/empty
  for "none" (e.g. `tech: null` = "no advance required").

## Table catalog

Each table below corresponds to one root table in the original
`Data/data.{}`. Field names are kept close to the originals
(also 4-letter codes) since they're already the modding vocabulary, but
given descriptive JSON keys where the 4-letter code would be opaque.

### `tables/commodities.json` (from `comm`, ~136 entries)

```json
{
  "brsw": {
    "name": "Bronze Sword",
    "base_price": 648,
    "flags": { "food": false, "luxury": false, "military": true, "medicine": false }
  }
}
```

- `base_price` — a good's starting price in a market and the reference for
  price, demand and production rules (see [simulation.md](simulation.md)).
- `flags` — drive victory-condition and AI-demand logic (a "military"
  commodity matters for `band`/`guar` equipping, etc.).
- Per-episode production recipes, obsolescence (`supe`/`infe`/`remo`), and
  demand are **not** in this table — they live in `episodes.json` under
  `epis.<ep>.comm.<id>` (see below), since they vary per episode/era.

### `tables/buildings.json` (from `bldg`, organized by culture/era set)

```json
{
  "eur1.mill": {
    "name": "Windmill",
    "culture_set": "eur1",
    "build_cost": 1200,
    "footprint": { "width": 2, "height": 2 },
    "category": "production",
    "type": "fmar",
    "military": false,
    "religion": false,
    "terrain": { "requires_dirt": false, "requires_water_adjacent": false },
    "sprites": { "default": "bldg.eur1.mill.cbaz" }
  }
}
```

- `footprint` corresponds to the original `futx`/`futy` and drives both
  placement legality and rendering (see [world-and-maps.md](world-and-maps.md)
  and [input.md](input.md)).
- `category`/`type`/`military`/`religion`/`terrain` come from the `defa`
  set's shared field vocabulary (`cate`/`type`/`mili`/`reli`/`dirt`).
- Production rates/recipes are **not** here — see `episodes.json`'s
  `epis.<ep>.comm.<id>.inputs`/`.rate`, keyed by the commodity produced,
  cross-referenced to the producing building via the commodity's
  `produced_by` field (clone-side denormalization computed by the
  extractor for convenience — see "Derived/denormalized data" below).

### `tables/transporters.json` (from `tran`, 33 entries)

```json
{
  "hors": {
    "name": "Horse",
    "depot_class": "cara",
    "is_boat": false,
    "anim": true,
    "wagons": [],
    "by_episode": {
      "ep00": {
        "capacity": 3,
        "cost": 150,
        "path_type": "none",
        "tech": "tcvn",
        "speed": { "none": 12, "road": 25, "trai": 20, "rail": 0, "cana": 0, "deep": 0, "dese": 0 }
      },
      "ep01": {
        "capacity": 3,
        "cost": 150,
        "path_type": "none",
        "tech": "tcvn",
        "speed": { "none": 18, "road": 32, "trai": 26, "rail": 0, "cana": 0, "deep": 0, "dese": 0 }
      }
    }
  }
}
```

This was previously a placeholder (`speed_class` -> "small constants table,
clone picks its own numbers") and is now **resolved**.
`epis.<ep>.tran` gives, for every transporter, exact `capa` (cargo
capacity), `cost` (purchase price), `path` (network type the transporter
itself needs to be based on, e.g. `cara`/`dock`/`port`), `tech` (advance that
unlocks it), and a **per-network-type speed map**
(`none`/`road`/`trai`/`rail`/`cana`/`deep`/`dese`). A speed of `0` for a
network means "this transporter cannot use that network at all" — this also
directly answers `entities.md`'s "per-transporter network access" question
(e.g. `kele`/`quff`/`reed` in `epis.ep03` only have nonzero `cana` speed;
`whee`/`cart` only have nonzero `road`).

Values vary **per episode** (e.g. Horse's `road` speed is 25 in `ep00` but 32
in `ep01`/`ep02`), so `by_episode` is a per-episode map, like
`episodes.json`, not a flat global table — the extractor populates it
directly from `epis.<ep>.tran`. `depot_class` (`cara`/`barg`/`ship`/`engi`,
from the root `tran` table) stays a flat top-level field since it's
episode-invariant. The transporter chart (from the original's manual) is now
optional/low-priority — it would only add flavor-text corroboration, not new
gameplay numbers.

### `tables/bandits.json` (from `band`, 18 entries) and `tables/guards.json` (from `guar`, 17 entries)

```json
{
  "atta": 0, "defe": 0, "forc": 0, "rang": 0, "spee": 0, "amphibious": false,
  "name": "...", "desc": "..."
}
```

`guards.json` entries additionally have `produced_by_building` and
`required_weapon` (commodity ID, e.g. `irsw`).

### `tables/technologies.json` (joins `tech.<ep>.<id>` + `epis.<ep>.tech.<id>`)

```json
{
  "ep03.pric": {
    "name": "...",
    "flavor_text": "...",
    "episode": "ep03",
    "cost": 1200,
    "available_at_tick": 600,
    "prerequisites": [],
    "unlocks": { "buildings": [], "transporters": [], "pathways": [] }
  }
}
```

`name` comes from `tech.<id>`; `flavor_text` is the episode's own where there is
one, else the common one. `extra.excl` is how many ticks the first buyer has the
advance alone ([simulation.md](simulation.md) "Advances").

### `tables/abilities.json` (from `abil`, 13 entries, indices 0-12)

```json
[
  { "id": 0, "name": "Pathfinding", "desc": "...", "bonus": 0, "rank": 0 }
]
```

This is the **one table that's an array, not an object** — the original
indexes it by small integer (`epis.<ep>.merc.<i>.abil`), and there's no
4-letter code to use as a key. Merchant roster entries reference abilities
by this integer index.

### `tables/episodes.json` (from `epis`, ~20 entries)

The largest/most structurally complex table. Per episode:

```json
{
  "ep03": {
    "name": "...",
    "regions": [ { "id": "uegy", "quotas": [0, 20, 15], "...": "..." } ],
    "start_year": -2000,
    "end_year": -1150,
    "ticks_per_year": 25,
    "list_order": 5,
    "no_ai": false,
    "victory_weight": 10000.0,
    "wealth_weight": 1.0,
    "luxury_sales": null,
    "late_tick": 5000,
    "trade_ratio": 0.2,
    "late_trade_ratio": 0.3,
    "players": [
      { "family": "Thebes Family", "region": "uegy", "x": 0, "y": 0, "money": 5000 }
    ],
    "guards": [ "mana", "noma", "arch", "char" ],
    "commodities": {
      "brsw": {
        "inputs": [ { "commodity": "irsw", "amount": 1 } ],
        "rate": 40,
        "produced_by_building": "weap",
        "research_required": "tbzw",
        "obsolescence": { "replaces": null, "inferior_to": null, "removed_by": null }
      }
    },
    "merchants": [
      { "name": "...", "hire_cost": 0, "ability": 4 }
    ],
    "technologies": [ "ep03.pric" ],
    "demand": {
      "dwel": { "rice": { "coins": 1, "interval": 4 }, "slkc": { "coins": 1, "interval": 6 } }
    },
    "path_prices": {
      "trai": { "none": 2, "road": 0, "trai": 0, "rail": 0, "cana": 50, "wate": 50 },
      "road": { "none": 5, "road": 0, "trai": 3, "rail": 0, "cana": 50, "wate": 50 },
      "rail": { "none": 0, "road": 0, "trai": 0, "rail": 0, "cana": 0, "wate": 0 },
      "cana": { "none": 20, "road": 50, "trai": 50, "rail": 0, "cana": 0, "wate": 0 }
    },
    "growth_threshold": 1.149999976158142,
    "decline_threshold": 0.699999988079071,
    "historical_events": [
      { "id": "hyks", "name": "Hyksos Invasion", "year": -1700, "type": "binv",
        "target": "legy", "min_length": 10.0, "max_length": 30.0 }
    ],
    "random_events": [ "patr", "raid", "binv" ],
    "bandits": [ "prim", "pira" ]
  }
}
```

- `random_events` is empty for an episode with only historical events, and
  `bandits` for one with none.
- `ticks_per_year` is the number of ticks in a game year, and events are checked
  at that interval. `growth_threshold`/`decline_threshold` drive the population
  check ([simulation.md](simulation.md) "Population"). `trade_ratio` and
  `late_trade_ratio` belong to computer players' trading and play no part in
  market rules.
- **`obsolescence`**: `replaces` is the older good this one replaces;
  `removed_by` is the good whose arrival removes this one; `inferior_to` is not
  used by market rules.
- **`rate`** is the ticks one unit takes to make at base price.
- **`demand`** is `{building_type: {commodity: {coins, interval}}}`: the coins a
  building adds for that commodity, and the ticks between additions at base
  price ([simulation.md](simulation.md) "Building demand").
- In `buildings.json`, **`demand_units`** is how many units of each good it
  demands a market's money for that good can build up to.
- **`path_prices`** (original `epis.<ep>.path`): the price per tile of laying a
  path. Each key (`trai`/`road`/`rail`/`cana`) is the type being laid; its value
  gives the price by what is already on the tile
  (`none`/`road`/`trai`/`rail`/`cana`/`wate`). E.g. a road costs 5 on open
  ground, 3 over a trail and nothing over a road. See
  [input.md](input.md) "Pathway construction".

Fields used by the map views: `map_art` (Episode Map art name,
`a_ui/wmap/<map_art>`), `rank` (Merchant Prince value; the screen shows it
× 100) and `signs` (`{suid: {name, mate, distance, peril, force}}`, where
`mate` is the signpost on the other region, and `peril` and `force` are how
likely and how strong a bandit encounter on the way is). Each map JSON's `special_points` lists its signposts
(`id` = `suid`, `kind`, `culture`, `x`, `y`).

Scoring fields: `victory_weight` and `wealth_weight` multiply the special points
and wealth (1.0 if unset), `rank` defaults to 1000, and `luxury_sales` (`ep08`,
`ep12`, `ep13`, else null) is `{made_in, markets: {region: [commodity]}}`, the
goods whose sale scores by market region; with `made_in` set the list is under
`""` and the unit must be made or sold in that region.

### `tables/strings.json` (from `text.{}` and `Ini/DetailDialog[].ini`)

A flat map of dotted keys to text. Keys from the `.ini` file, which holds some
window text, are `ini.<Section>.<key>`. The victory texts of `ep02`, `ep03`,
`ep09` and `ep14` are rewritten to match how their population bonus is scored.

### `tables/high_scores.json` (from `scores.{}`)

`{episode: [{score, name, family}]}`, highest first: the High Scores table the
game is installed with. `family` is the 1-based `play` record.

### `tables/anims.json` (from `anim.{}` `bldg`)

`{script_name: script}`: the building animation scripts, as their text
([rendering.md](rendering.md) "Building animation"). `buildings.json.anim` names
one where a building has its own choice. The further frames of a farm or mine are
the sprites `bldg.<id>.f<n>`.

### `tables/map_colors.json` (from `data.{}` `game.colo`)

RGB triples by id; `unse` is the colour of a building switched off in a map
key. A building's own colour is `color` in `buildings.json` (`defa`
`redd`/`gree`/`blue`).

### `tables/events.json` (from `even`)

```json
{ "ambassadorial_visit": { "name": "Ambassadorial Visit", "desc": "..." } }
```

Event timing and effects are specified in [simulation.md](simulation.md)
"Episodes & events". They need the type's scope, lengths and multipliers
(`scop`, `mind`, `maxd`, `spec`, `food`, `luxd`, `medd`, `mild`) and each
episode's historical events and random type list, in addition to the names.

### `tables/terrain.json`, `tables/misc.json`, `tables/particles.json`

Low priority — `terrain.json` mainly feeds tile texture selection (see
[world-and-maps.md](world-and-maps.md)); `misc.json`/`particles.json` are
carried through as opaque key/value blobs for now.

`game` (global engine constants, root `data.{}` table) is **not extracted
as a general-purpose table** — but its economy constants **are** extracted into
`config.json` (see "Tunable constants" below); the rest of `game` (UI colors and
timers, combat and similar fields) is not modeled — the clone defines its own
UI/engine config for those.

## Transporter sprites and `tables/units.json`

Ids are `unit.<tran>.pla<1-4>.row<r>.dir<0-7>.<frame>`: one `pla` per family
colour; `row0` is the unit, other rows its wagons; `dir0` is north-west, then
clockwise. `units.json` maps transporter and row to `frames` (walk cycle
length) and, for those that smoke, `smoke`: eight `[x, y]` offsets from the
placement point, one per direction.

## Sprites

Each sprite is extracted to a single RGBA8888 PNG named after its full
original path with `/` replaced by `.` (e.g. `bldg.cher.cbaz.png` from
`bldg/cher/cbaz`). The manifest's `sprites` array records each sprite's
pixel dimensions so the game doesn't need to query SDL for layout decisions
before the texture is loaded.

For the spike, sprites are loaded individually via `IMG_LoadTexture`. Once
the game needs many sprites, see [rendering.md](rendering.md) for the atlas
packing strategy — atlas packing is a **rendering-layer concern** and
doesn't change this directory's per-sprite PNG format (the atlas is built
at game startup from the individual PNGs, not by the extractor), keeping
the extractor simple and the PNGs independently inspectable/moddable.

## Loader design (C++)

```cpp
namespace opente::data {

struct Manifest { int format_version; std::vector<SpriteEntry> sprites; std::vector<TableEntry> tables; };

class DataRegistry {
public:
    // search_paths: base game_data first, then mod overlays in priority order
    static DataRegistry load(const std::vector<std::filesystem::path>& search_paths);

    const Commodity& commodity(std::string_view id) const;   // throws on unknown id
    const Building&  building(std::string_view id) const;
    // ... one accessor per table type
};

} // namespace opente::data
```

- **Overlay merging**: for each table, later search paths' entries are
  merged into earlier ones *by ID* (added or overridden field-by-field at
  the JSON-object level — a mod can override just `base_price` for one
  commodity without restating the whole record). Sprites are resolved by
  filename, last-search-path-wins.
- **Typed structs, generated or hand-written**: each table gets a plain C++
  struct (`Commodity`, `Building`, ...) populated via `nlohmann::json`'s
  `from_json` overloads. No reflection/codegen needed at this scale (~16
  tables); hand-written `from_json` per struct is fine and keeps errors
  readable.
- **Cross-reference resolution**: references are stored as `std::string`
  IDs in the structs (not resolved pointers) — resolve to a reference/index
  on demand via the registry's accessors. This avoids load-order
  dependencies between tables and keeps structs trivially copyable/
  serializable for save games.
- **Fail-fast validation**: after loading all tables, run a validation pass
  that resolves every cross-reference once and aborts with a descriptive
  error listing all broken references found (not just the first) — this
  catches mod typos early and in one shot.

## Derived/denormalized data

Some convenience fields (e.g. a commodity's `produced_by_building`,
read from `epis.<ep>.comm.<id>.prod`) are **computed by the
extractor at extraction time** and written into the JSON, rather than
computed by the game at load time. Rule of thumb: if a derivation is
*pure* (depends only on the base tables, no game state) and would otherwise
require every consumer to repeat an O(n) scan, compute it once in the
extractor. Keep the extractor's derivation logic in one place
(`tools/extractor/tables/derive.py` or similar) and document each derived
field's source in a comment, so it's clear it's not ground truth from the
original format.

## Extractor startup flow

The extractor needs to know where the player's unpacked Trade Empires
installation lives (the directory containing `Trade Empires.exe`,
`Data/`, etc.) before it can run.

1. **With no arguments** (or `--gui`) it opens a window for picking the game and
   output folders, with a progress bar and log. The folders are remembered for
   the next run.
2. **With `--game-dir` or `--output`** (or `--cli`) it runs on the command line.
3. **Validation**: a game folder is valid if it, or its `Trade Empires`
   subfolder, contains `Trade Empires.exe`, `Data/data.{}` and `Data/bldg.{}`.
4. The output folder defaults to `game_data`.

## Tunable constants

The economy constants are listed in [simulation.md](simulation.md) "Economy
constants"; most come from the `game` table of `data.{}`. The clone collects
them into `tables/config.json` with descriptive names so that a balance mod can
change them. It also holds `demand_levels`, the least demand in coins a tick
shown as each level of the demand window's pictures, and the bandit constants
`parley_factor`, `bandit_loot_kept`, `bandit_force_value` and
`bandit_recovery_ticks`, and for the game play tips
([ui.md](ui.md)) `no_route_reminder_ticks`, `pause_tip_tick` and
`victory_tip_tick`.

## Open questions / RE gaps

- ~~**`tech.<ep>.<id>.excl`**~~ **Resolved** — a tick-count "exclusivity
  window" countdown (values `0` or `600`). When a tech is purchased, if
  `excl > 0`, the tech enters a countdown state lasting that many ticks; the
  progress-panel UI shows `pric` scaled by the fraction of the countdown
  elapsed (snapped to 5% steps). `excl == 0` means no such window. In
  `technologies.json`, this is `exclusivity_ticks: int`.
- **`game` table** (global engine constants like cursor timing/UI colors) —
  not modeled; the clone has its own UI/engine config.

(Resolved: `epis.<ep>.dmnd` -> `demand`, `epis.<ep>.path` -> `path_prices`,
and transporter speed/capacity/network-access -> `transporters.json`'s
`by_episode.<ep>.speed` — see "Table catalog" above.)
