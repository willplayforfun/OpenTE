# UI

This document specifies the clone's UI: widget framework, HUD, and the
core dialogs (market, build menu, building info). The original implements
roughly one C++ class per dialog (`T*Window` classes from the RTTI
inventory) backed by large UI resource containers (`a_ui`/`d_ui`/`m_ui`)
whose pixel-level layout has been **partially** reverse-engineered. The
HUD bars (top bar `bart`, bottom toolbar `barb`, map viewport) have been
decoded to pixel-exact coordinates — see `documentation/toolbar-re.md`.
The clone uses those exact rects for the always-visible chrome; for dialog
panels, it specifies a small, modern widget framework informed by what data
the original exposes (market prices, building status, build menus) rather
than their exact pixel chrome.

## Widget framework

A minimal immediate-mode-flavored widget layer is sufficient — no need for
a full retained-mode UI toolkit:

```cpp
namespace opente::ui {

struct Rect { int x, y, w, h; };

class Widget {
public:
    virtual ~Widget() = default;
    virtual void layout(Rect bounds) = 0;
    virtual void render(Renderer& r) const = 0;
    virtual bool handle_event(const SDL_Event& e) = 0; // true = consumed
};

class Panel : public Widget { /* container, holds children */ };
class Label : public Widget { /* text */ };
class Button : public Widget { /* clickable, on_click callback */ };
class Image : public Widget { /* sprite from SpriteAtlas */ };
class Checkbox : public Widget { /* boolean toggle, on_toggle callback */ };
class ScrollPanel : public Widget { /* clips + scrolls a child via mouse wheel/drag */ };

class UIManager {
public:
    void open(std::unique_ptr<Widget> dialog);  // pushes a modal/non-modal dialog
    void close(Widget* dialog);
    bool handle_event(const SDL_Event& e);      // dispatches to top-most widgets first
    void render(Renderer& r);
};

} // namespace opente::ui
```

- **Screen-space only**: UI widgets render in screen space (not affected by
  camera pan/zoom), per [rendering.md](rendering.md).
- **Text rendering** (SUPERSEDES the original "use SDL_ttf" plan): the clone
  renders the original's **own bitmap fonts**, extracted from `Data/font.{}`
  to glyph atlases (`game_data/fonts/<face>_<pt>pt.{png,json}`) and drawn via
  `render::BitmapFont` / `render::FontCache` (`fonts.get("seri", 11)`). Four
  faces: `clea` (mixed-case), `seri`/`sans` (**small-caps faces** — lowercase
  codepoints are small-capital glyphs), `cour` (mono). This was chosen over
  `SDL_ttf` because the small-caps look and exact metrics are integral to the
  original's appearance and come *for free* from the real glyphs — there is no
  runtime case/scale transform. UI strings come from the extracted `strings`
  table (`Data/text.{}` → `DataRegistry::text("cons.labl.titl", fallback)`),
  with `[N …]` placeholder substitution. See `documentation/cons-panel-re.md`
  (fonts/small-caps), `documentation/04-other-formats.md` (`text.{}` strings).
- **Sprite-skinning** (buttons, panel backgrounds, icons): drawn via
  `Image` widgets referencing `SpriteAtlas` entries from extracted UI
  sprite sheets (`a_ui`/`d_ui`/`m_ui` — **extraction itself is done**, see
  "Open questions / RE gaps" below; only extractor wiring + sprite-to-widget
  mapping remain). Until that wiring lands, use flat-colored `SDL_Rect`s as
  placeholders — this should not block building out the dialogs'
  *functionality*.

## Startup flow & dialogs

*Not built yet, apart from an error box when `game_data` is missing or cannot
be loaded: there is no folder picker, `OpenTE.ini` or mod selection.*

Before the main menu appears, the game runs two pre-flight checks. Both are
**modal and blocking** — nothing else renders until they're resolved. See
[data-model.md](data-model.md) "Launch configuration" for the `OpenTE.ini`
format and `game_data/` resolution rules, and
[modding.md](modding.md) for `mod.json`/`mods_enabled.json`.

### 1. `game_data/` location check

Runs first, since nothing else (including loading the bundled UI font) needs
`game_data/`, but the mod list in step 2 is read from alongside it.

1. Resolve the `game_data/` path per data-model.md (ini override, else
   `./game_data` next to the executable).
2. If the resolved path is missing or fails manifest validation
   (`manifest.json` absent or `format_version` mismatch), show a native
   message box (`SDL_ShowMessageBox`, since no renderer/font is guaranteed
   yet) explaining the problem (e.g. *"game_data was not found next to
   Trade Empires Clone.exe. Run the extractor first, or pick the folder
   where it was generated."*) with two buttons: **Exit** and **Pick
   directory**.
3. **Exit** quits immediately (return code != 0).
4. **Pick directory** opens a native folder-picker (`NFD_PickFolder` from
   `nativefiledialog-extended`, new vcpkg dependency). The chosen folder is
   re-validated against the same manifest check.
   - If valid: write it to `OpenTE.ini` (data-model.md) and continue to
     step 2.
   - If invalid: show the explanation dialog again (step 2), looping
     until the user either picks a valid directory or chooses **Exit**.

### 2. Mod selection dialog

Runs after `game_data/` is confirmed valid, using the in-engine widget
framework (so it can use `SDL_ttf` + the bundled font and the real
`UIManager`).

1. Scan `mods/` (next to the executable) for subdirectories containing a
   `mod.json` (modding.md). If none are found, skip this dialog entirely —
   proceed straight to the main menu with no overlays.
2. Otherwise, open a modal dialog: a `ScrollPanel` containing one row per
   discovered mod, each row a `Panel` with three children — a `Label` for
   `mod.json`'s `name`, a `Label` for its `description`, and a `Checkbox`
   reflecting whether the mod is currently enabled.
3. Initial checkbox state comes from `mods_enabled.json` (modding.md) next
   to `game_data/`; mods present in `mods/` but absent from
   `mods_enabled.json` default to **unchecked** (new mods are opt-in).
4. A **Continue** button closes the dialog, writes the current checkbox
   states back to `mods_enabled.json`, and proceeds to
   `DataRegistry::load` with the search path
   `[game_data/, ...enabled mods in mod.json load_priority order]`.

### Open questions

- **Folder-picker library**: `nativefiledialog-extended` is the leading
  candidate (actively maintained, vcpkg port, native dialogs on
  Windows/macOS/Linux) but hasn't been spiked yet — confirm it builds
  cleanly via vcpkg manifest mode alongside the existing SDL2/SDL2_image/
  nlohmann-json deps before relying on it.
- **Re-validation message wording**: when a picked directory is invalid,
  the dialog should say *why* (missing `manifest.json` vs. wrong
  `format_version` vs. not a directory) rather than a generic "invalid
  directory" — exact strings are a polish item for
  [implementation/](../implementation/).

## Options

OpenTE's own design in the original's look, on the menu screens' 1024×768
canvas. Which setting goes where depends on whose it is:

- **A game's options** are fixed for that game (and in multiplayer apply to
  every player). They are chosen on New Game's family screen.
- **The player's settings** apply to every game, can be changed at any time and
  take effect at once. They are on the main menu's Options screen.

### Options screen (`ui/options_menu.*`)

Options on the main menu replaces the menu's buttons with **Interface**,
**Audio**, **Controls** and **Back**, over the Load Game screen's background
(`a_ui.main.dark`, the right side shaded). A section's button opens its panel on
the left, between the background's borders and clear of the shading; the same
button closes it. The Back key closes the panel, then leaves the screen.

| Section | Contents (default) |
|---|---|
| Interface, "Display" | Full screen (off); Lock cursor to window (off, see [input.md](input.md) "Camera controls"); UI Scale, x1, x1.5, x2, x3 and x4 side by side (x1) |
| Interface, "Help" | Show game play tips (on) |
| Interface, "UI" | Switch to the merchant list after hiring; close the route panel after saving; prevent overloading; warn if route edits are not saved; list all transporter types (all on) |
| Audio | Sound and music volume (75) |
| Controls | Scroll speed (800); the key list, two slots an action |

In the key list a left click waits for a key, with any modifiers, and a right
click empties the slot. A key another action has is taken only after a
confirmation. Waiting is ended by the on-screen Cancel button, as every key,
Esc included, can be bound. Reset to Defaults asks first. The help line reads
"Left click to set binding; Right click to clear."

With overloading not prevented, a stop may be overloaded while a route is being
written, but the route still cannot be saved that way.

### New Game options (`ui/new_game_scene.*`)

An Options button between Cancel and Begin shows and hides a panel: Disable
Combat, Turn off random events, Turn off historical events, and Disable opponent
merchant families, greyed until there are opponents. The choices are remembered
for the next new game.

**Planned:** in place of "Disable opponent merchant families", a button in this
panel opens a full panel that sets each other family to Modern, Classic or None,
with a difficulty for Modern. This is for single player. The default opponent is set
in the main menu's Options. See [opponent-ai.md](opponent-ai.md) "Choosing
opponents". The panel's layout is not designed yet.

### Look (`ui/option_list.*`, `ui/menu_widgets.*`)

The stone panel is the art `main.brik`, drawn at 100/255 brightness. Tick boxes
are square and drawn in code. Settings are kept in `settings.json` in the
player's folder, beside the saves (`core/settings.*`).

## HUD (always visible)

**Pixel-exact layout is now fully RE'd — see `documentation/toolbar-re.md`.**

Screen is 1024×768. The fixed HUD occupies the top 20px and bottom 55px,
leaving a 951×681 map viewport at (10, 24).

### Top bar `bart` — (0, 0, 1024, 20), sprite `tool.topb`

Sub-views within the top bar (coords relative to bar's top-left):

| x, y | w, h | Content |
|------|------|---------|
| 8, 2 | 129, 18 | Text: treasury / player gold |
| 146, 1 | 22, 18 | `spee` small button (speed –) |
| 173, 1 | 161, 20 | `spee` speed display/selector |
| 429, 1 | 22, 18 | `rena` small button (confirm name?) |
| 458, 1 | 185, 20 | `rena` player name display / editable field |
| 760, 2 | 110, 18 | Text: in-game date / era |
| 884, 2 | 100, 18 | Text: score / ranking |
| 986, 3 | 12, 12 | Small button: options / game menu |

### Bottom toolbar `barb` — (0, 713, 1024, 55), sprite `tool.botb`

OpenTE places the bar at (0, 714, 1024, 54), so the art is flush with the
screen's bottom edge.

`tool.botb` (1024×54) is the bottom bar background — a plain stone bar with
**no button icons baked in**.  All 8 mode button sprites are rendered
dynamically every frame: frame 1 (right half) = unselected, frame 0 (left
half) = selected/active.  This is confirmed by the SetSprite call at
`0x53e51d` in the TSilkRoadView constructor and the per-button frame fields
`[sub+0x6c]=2` (frame count) and `[sub+0x70]=1` (initial frame = unselected).

Mode button positions within barb (left group y=14, right group y=12):

Each button has `frame_count=2`, `initial_frame=1` (right half = unselected).
On selection, render frame 0 (left half). Frame width = sprite_width / 2.

| Tag  | x, y (in barb) | w, h | Sprite | Frame 0 (selected) | Frame 1 (default) |
|------|----------------|------|--------|--------------------|--------------------|
| play | 28, 14 | 35, 33 | tool.play 70×33 | left 35px | right 35px |
| rout | 84, 14 | 35, 33 | tool.rout 70×33 | left 35px | right 35px |
| cons | 141, 14 | 35, 33 | tool.cons 70×33 | left 35px | right 35px |
| tech | 197, 14 | 35, 33 | tool.tech 70×33 | left 35px | right 35px |
| terr | 765, 12 | 35, 33 | tool.terr 70×33 | left 35px | right 35px |
| regi | 816, 12 | 36, 33 | tool.regi 72×33 | left 36px | right 36px |
| worl | 866, 12 | 35, 33 | tool.wmap 70×33 | left 35px | right 35px |
| game | 966, 12 | 35, 33 | tool.game 70×33 | left 35px | right 35px |

Center band (`hot1`/`hot2`/`hot3`): the **mode-button tooltip area**. Hovering
a button shows its name in `hot1` (287,12,450,14) and, for the 5 toggle/control
buttons, a `"Click to …"` description in `hot2` (287,26,450,14); the 3 map
buttons show the name only (single line, `hot3` 271,12,482,29). The strings are
EXE defaults loaded by the original via the `.ini` layout system — NOT the
`text.{}` `strings` table. See `documentation/toolbar-re.md` "Toolbar tooltips"
for the verbatim per-button strings; implemented in `game/src/ui/hud.cpp`.

### Map viewport

Rect: (10, 24, 951, 681) — not full-width; 10px left margin, 63px right gap
(for the side panel / construction panel when open).

## Map views

Keys 1 / 2 / 3 and the bottom-bar `terr` / `regi` / `worl` buttons switch
between the terrain view, the Region Map (the whole region, with four map
keys) and the Episode Map (the episode's regions, victory conditions and
scores). The view buttons never look selected. Layout, colours, text styles
and input are in the RE project's `documentation/map-views-re.md`;
implemented in `game/src/gameplay/{region,episode}_map_view.*`.

On the Episode Map the Scores panel shows the date and, for each family in
`play` order, its name and rank in its colour, Wealth, Special and Total.

## High Scores

`ui/high_score_scene.*`, from the main menu or at the end of an episode: the
episodes with scores on the right, the selected one's best five on the left
(place, name, family, score, rank) over its darkened map. At game over a panel
gives the score and rank, a good enough score is named in place, and the buttons
are Main Menu and Continue Game. The score is entered on leaving, by either or
by Escape.

## Dialogs

### Build menu

- List of available buildings/pathways for the current player, grouped by
  category (`buildings.json.category`). Only what the family's advances allow is
  listed ([simulation.md](simulation.md) "Advances").
- Dwellings are never listed and cannot be built by a family; they appear and
  disappear as a market grows and declines.
- Clicking an entry enters `InputMode::PlacingBuilding`/`PlacingPathway`
  (see [input.md](input.md)).
- **Fonts / labels (RE-exact, `documentation/cons-panel-re.md`)**: title +
  categories + name + conf/cancel labels = `seri`; list rows + description body
  = `sans` (both small-caps faces). All label text is the verbatim
  `cons.labl.*` string from the `strings` table — never uppercased/transformed.
  Full-caps headers (e.g. `MARKETS`, `C O N S T R U C T I O N`) are full caps
  because the *source string* is; the cancel button + building names are mixed
  case → render as small caps. List rows use the `stdc.sele` highlight
  (194×17), not the wider `cons.sele` category bar. Implemented in
  `game/src/ui/build_menu.cpp`.

### Windows over the map

Markets, farms and mines, workshops, demand buildings and signposts each have a
window, described below. What they share is in `gameplay/map_window.*`: a window
opens centred on its subject and stays on the canvas, is dragged by anything but
its buttons and list, and closes by its button, by Escape (the newest first) or
when its subject is gone. There is at most one for each subject.
`gameplay/map_windows.*` holds those that are open.

### Market window

Pointing at a market in the terrain view shows its radius in yellow, and a left
click opens its window (on the region map, a right click does): 504x431
(`a_ui/mark/back`), centred on the market. Exact
rects, fonts and formulas are in the RE project's `market-window-re.md`; follow
them. Windows over the map are drawn over the side panels.

- **Header**: the market's name; when and by whom it was founded; the number of
  dwellings; a bar showing where the living standard lies between decline and
  growth ([simulation.md](simulation.md) "Population"); a box per family with the
  number of its merchants there (not counted yet: it always reads 0); and an
  upgrade button with its price when the next market tier is available.
- **Rows**, one per active good, scrolling: units on offer, whether it is
  demanded and produced here, icon and name, a falling or rising arrow sized by
  the price history's change, base price, price (coloured by its side of base),
  and a demand meter marked in whole units of money waiting.
- **Order**: goods the dwellings demand, then other demanded goods, then
  produced ones, then the rest.
- **Bottom strip**: one of four sentences on how the town is doing; with a row
  selected, that good's buyers (from the right) and sellers (from the left).

- The upgrade takes the difference of the two tiers' prices and keeps the goods;
  it is refused if the player cannot pay or another market is within reach of
  the new radius.

Clicking a selected row again deselects it. Hints show in the bottom bar.
Pointing at a row's icon or name says what the good is and who makes it ("...
is a food resource." / "These are produced by: ..."). A queue icon of a farm or
mine is only named, as those are never owned.

A market is named when built, after the nearest city: its plain name within an
emporium's radius, else its compass form ("Eastern Mycenae"), one neighbouring
form, then the region's spare names. No name is given twice. Names label markets
in the terrain view and on the region map.

A game starts with no markets. Within a group, goods are in commodity-id order.

### Resource window

A left click on a farm or mine opens a 256x165 window (`a_ui/reso/back`), centred
on it: the building's name, "Producing" or "Shut down", the good's icon and name
(with the same hint as a market row), and a meter of how much of the unit in hand
is done.

### Demand window

A left click on a demand building or a dwelling opens a 256-wide window: its
name, then under "DEMANDS:" a scrolling list of the goods it asks for, each with
its icon, a picture of how much it asks (`a_ui/dmnd/lev1`..`lev8`, by coins a
tick against `demand_levels`) and its name. A dwelling has the population tip
under the list, and a building that allows guards names them ("Allows Guard:
..."); both use the taller background (`a_ui/dmnd/bbac`), others the shorter
(`sbac`). Bridges have no window.

The goods there from the start are listed by id, and later ones are added at the
end as they become available. A newer good stands in for the one it replaces,
whose demand counts towards the newer one's picture. A good is not listed once
its `inferior_to` good is available. A guard is named if it needs no weapon or
one of its weapons is available.

### Production window

A left click on a workshop opens a 256-wide window (`a_ui/prod/back`): its name,
its money, its owner or "Independent", and one 40-pixel row per line. A row has
the inputs with "have / need" under each, an arrow filling as the unit is made,
the output and, on the player's own
buildings, the off, automatic and active buttons. Under the rows an unowned
workshop has a Purchase button with its price; an owned one a plain edge. Hints
come from `prod.hint.*`, and the icons describe their goods.

Under each output is "auto" (an automatic line of an owned workshop), else "on"
or "off". The text is light blue while the line is working and red while it is
not.

### Placement-error message

A refused building or pathway click shows the original's own text,
`uist.mess.<code>` from the string table (codes in [input.md](input.md) /
the RE project's `building-placement-re.md`).

Messages stack under the top bar at (10, 24), 10 px right of the side menu when
it is open (owner confirmed): icon `d_ui` `bcmi.uerr` or
`bcmi.tips` (32x32 at item offset 3,4), then white `seri`/12 text with a black
outline from x=46. A single line is centred on the icon. Each lasts 15 seconds; clicking the icon dismisses it,
shift-click dismisses all.

### Game play tips

Messages with the `bcmi.tips` icon, silenced by the player's "Show game play
tips" setting. A new game opens with the episode's `epis.blur.<ep>.star`. The
rest are `uist.mess.<code>`, each given once a game (the given ones are saved;
loading a game does not repeat them):

| Code | When |
|---|---|
| `bmar` | a market is first picked in the build menu |
| `rivp` | the `dock` is first picked |
| `fmar` | the player's first market is built |
| `orou` | the route panel opens with more than one market in the world |
| `rpau` | the game passes tick `pause_tip_tick` |
| `rvic` | the game passes tick `victory_tip_tick` |
| `ldwe` | a dwelling is first lost |
| `cdwe` | a new good that dwellings want falls due |

The setting also silences three messages that repeat:

- `cann`, when an advance falls due (free or on sale): one for each good it
  brings that some building demands, naming those buildings.
- `mnor` (`warn` icon), every `no_route_reminder_ticks`, for each of the
  player's merchants without a route now and at the look before.
- `mimp` (`warn` icon), a merchant kept waiting at a market.

While a building is being placed or a pathway is being built, every existing
market's radius is drawn in yellow. A pending market's own radius is orange.

### Advances

**Panel** (toolbar button; the clock keeps running): two lists, "New Advances"
(for sale, then those another family keeps) and "Owned" (bought first, then free
or licensed), each in the episode's order. Selecting a row shows the advance's
name and a description: prerequisites, pathways, transporters and buildings it
brings (no commodities), then its text. A for-sale row has a Purchase button; an
advance the family has alone has a License button when there are rivals. A
button that would do nothing is not shown. Flag marks show who has an exclusive
advance.

Pointing at a heading, a button or its label, or a row shows a hint in the
bottom bar (`prog.hint.*`). A row's hint says how the advance stands: for sale,
for licence, another family's, the family's alone, offered for licence, or
simply usable.

**Pop-up** "A New Advance": when a paid advance goes on sale and the family can
pay, with Purchase and Reject. Above its text it lists the prerequisites,
pathways, transporters and buildings, but no commodities. It opens in the middle of the screen and cannot be
moved. Everything behind it is dimmed, the clock stands still and nothing else
responds until one of the two is clicked.
Rejected or unaffordable advances are announced by a message.

The rules are in [simulation.md](simulation.md) "Advances".

## Notifications / toasts

A small queue of transient on-screen messages (building complete,
event triggers) — corresponds to the
original's "Building complete!" toast.
Implementation: `UIManager::push_toast(text,
duration_ms)`, rendered as a fading label stack in a corner of the screen.

## Open questions / RE gaps

- ~~**Original UI sprite extraction**~~ **Resolved**: `a_ui,6.{}` (181
  leaves, RGB565), `d_ui,5.{}` (379 leaves, ARGB4444), and `m_ui,u.{}` (111
  leaves: 93 RGBA8888 terrain textures + 18 palette RGBA) all decode with
  zero fallbacks via the sprite extractor. The screens built so far are drawn
  from these sprites with the original's bitmap fonts.
- ~~**Original bitmap font format** (`Data/font.{}`)~~ **DECODED & USED**: the
  glyph-atlas format is reverse-engineered and the clone renders the real
  fonts (see the "Text rendering" bullet above and `cons-panel-re.md`). The
  earlier "use SDL_ttf, don't RE the font" plan is superseded.
