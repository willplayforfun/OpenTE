# Opponent AI Plan

Builds [opponent-ai.md](../spec/opponent-ai.md). This document holds the order of
work and the code changes. The spec holds the behaviour. The original's
behaviour is in the RE project's `ai-re.md`.

**Status:** stages 1 to 3 are built. For stages 4 and 5 only what surrounds the
Modern AI's decisions is built (see "What the Modern AI has" below); the decisions
themselves are to be written together with the project owner. Classic is not
started and not offered.

## What the Modern AI has

In `game/src/ai/`:

- **`strategy.cpp`: `decide`** is where the decisions go. It is empty, so a Modern
  family does nothing. It is asked about one occasion at a time (the family's
  affairs, a merchant, bandits, an ability) and answers with one command, or
  nothing when done. What it remembers goes in `notes`, which is saved.
- **`AIController_Modern`** (`ai_controller_modern.cpp`; `AIController_Classic`
  will be its counterpart) throttles what goes in and comes out: it waits out
  the reaction time after something happens, gives commands no faster than the
  actions a minute, stops with the game and saves itself. It does not otherwise
  pace the thinking. A reaction time applies to idle merchants, encounters and
  abilities; with none waiting the strategy is asked about the family at once.
- **Utilities:** `survey` (what markets make and ask for, a quick straight-line
  travel time), the view's `journey` (travel time along the way a merchant would
  take), `reckon` (margins, demand, the cost of each answer to bandits), `sites` (where
  to build, how to lay a path). A market's recent prices are in the view.
- **`data/ai.json`:** reaction time and actions a minute by difficulty.
- **`tools/ai_run`** plays headless games; `tests/ai_test.cpp` checks the
  harness with a strategy of its own.

## Set aside, to bring back if wanted

- **Burst actions.** Actions not taken were saved up, to at most
  `burst_actions` (4) in `data/ai.json`, so a family could act in quick
  succession after a quiet spell. Now none are saved: commands are at least
  60 / actions-a-minute seconds apart. To restore it, keep a count of actions
  that refills at the rate, capped at the setting, and take one per command.
- **Judgement settings by difficulty:** markets considered, estimate error,
  whether it counts its own effect on prices and uses backhauls, and the payback
  horizon. **Personalities** (industry, reach, risk, licences, cash reserve,
  minimum rate, ability preference) went with them. The spec still describes
  both; they return as the strategy needs them.

## Where the code stood before stage 1

Rival families were already in a game, with money, a colour and a headquarters
(none in `no_ai` episodes). They do nothing, and much of the game assumes one
human family:

| Area | Today | Needed |
|---|---|---|
| Actions (`GameSession`) | hiring, routes, advances, upgrades, workshop purchase and line setting act on the human | every action takes a family |
| `sim::build`, `sim::lay_path` | take an owner, answer only yes or no | a reason for a refusal; a check that the family's advances allow it |
| Routes | one list | one list per family |
| Headquarters | one `home_` | one per family |
| Transporters on offer | the human's advances (`knows_transporter`) | the owner's |
| Workshop lines | manual only for `Economy::set_player` | manual for human and Modern families |
| Bandits | only the human's merchants; money and ransom are the human's | every family except Classic |
| Abilities | rivals take the better ranked at once | a Modern family is offered the choice |
| Questions | stop the clock | only a human's stop it (single player) |
| Advance offers | asked of the human | unchanged; rivals read what is on sale |
| Saves | routes for the one human | routes and controller state per family |
| UI | merchant panel, idle reminders, route editor and map clicks take every merchant and route | the player's own only. Rival merchants stay on the map and in market windows and queues, but cannot be clicked |

## Structure

```
game/src/sim/          GameSession; Command, Result, PlayerView
game/src/ai/           opente_ai library
    ai_controller_modern.cpp   Modern: the harness
    strategy.*         Modern: the decisions
    classic_*.*        Classic: planner, family decisions, building, pathways
game/tools/ai_run.cpp  headless games
```

- **`Command`** is a `std::variant` of plain structs, each with its family
  number. `GameSession::apply(command)` validates, applies and returns a
  `Result` (done, or refused with a reason). It grows out of `Outcome`.
- A human's command is applied at once, between ticks, so that orders given
  while paused still take effect. AI commands are also applied between ticks.
- A Modern controller is run on **real time that stops while the game is stopped**
  and ignores game speed and frame rate (the clock `animation_ms` already keeps).
  Its reaction time and actions per minute are counted on that clock. A Classic
  controller keeps the original's periods, which are in game ticks.
- A pathway command carries the path type and the points; the session plans and
  prices it again.
- **`PlayerView`** holds the world (read-only), market snapshots, merchants on
  the map and the family's own money, routes and advances. It has no rival
  routes. Market helpers such as `markets_linked` take the snapshot, not
  `Economy`, so the AI can call them.
- **Enforcement:** the AI library's build defines `OPENTE_AI`, and
  `game_session.h` and `economy.h` `#error` on it. Linking alone would not stop
  an AI from reading inline accessors.

## Stages

Each stage builds, passes the tests and leaves the game playable.

### 1. Families in the simulation

- `GameSession` actions take a family: the rows of the table above, except the
  UI and controller state.
- `knows_transporter`, `can_build`, hiring and hire price read the family's own
  state. Each family has its own roster of candidates.
- Bandit encounters and graduations are queued per family. A pending question
  holds only the merchant concerned if its family is not the local one.
- Save format: routes and headquarters per family; an upgrade for old saves.
- The UI filters to the local family, and a rival's merchant cannot be clicked.
- Check in the EXE which messages name a rival, and match them.

Test: a second family driven by test code hires, saves a route, trades, buys an
advance and builds; its money changes and the player's does not; save and load.

### 2. Commands and `PlayerView`

- Add `Command`, `Result` and `apply`. Move every UI controller to them:
  construction, merchants, routes, advances, combat, graduation, and the market
  and building windows.
- Add `PlayerView`. The screens may keep reading the session; what the AI needs
  must be in the view.
- Developer tools stay direct calls.

Test: each command accepted once and refused once with the right reason.

### 3. Family setup

- A button in the New Game Options panel, in place of the greyed "Disable
  opponent merchant families", opens a full opponent panel: Modern, Classic or None
  for each other family, and a difficulty for Modern. Nothing is offered in `no_ai`
  episodes. Single player only.
- The default opponent is added to the player's settings and to the main menu's
  Options, under Interface.
- `NewGameSettings` and saves record kind, difficulty, personality and seed.
- `ai::PlayerController` with a controller that does nothing. Classic is not
  offered yet, and a Classic default gives Modern.

### 4. Modern: observer and trader

- `tools/ai_run`: plays an episode with every family computer-controlled and
  writes money over time, idle share, losing trades and refused commands. It
  comes first, so that the trader is judged on it from the start. It counts the
  real time a run stands for at a chosen game speed (1x unless told).
- The pace limits: a reaction delay and an actions-per-minute budget.
- Market memory, candidate scoring, claims, then routes and hiring enough to
  give the trader merchants.
- Saves hold everything the controller remembers (price history, claims, current
  project, random generator), so that a loaded game plays on as it would have.
  Test: a run saved and loaded partway matches one that was not.
- Bounded work per tick, families staggered.

Exit: over several seeds per episode, Modern families end richer than they started,
with few losing trades and no repeated refusals.

### 5. Modern: investor, difficulty

- In order: hiring and advances; workshops and markets; pathways.
- Payback ranking, shortage and glut handling, reserve, one project at a time.
- `tables/personalities.json` with Standard. It is authored in OpenTE, not
  extracted, so it lives with the game's own data.
- The difficulty table. Starting values are chosen here and tuned with the
  runner; it also reports buildings never used.

### 6. Classic

**6a. Finish the reverse engineering** (before the code that depends on it).
These parts of `ai-re.md` were only skimmed or are unsettled:

- the price-over-base signal and the demand-building branch;
- building tasks 1 and 2 and their tie-breaks;
- depot sites, links across regions, and the detour when there is no direct
  route;
- the order of tests when filling a load, and topping up before a sale;
- how buy, deliver and wait orders map onto `Stop`.

**6b. Data.** Export `tune` (`tpur`, `mers`, `ratt`, `frez`, `fspr`, `tred`,
`umor`, `bmor`, `ctry`, `cski`, `dwwt`, `vter`, `dwad`), `uber.play`, and per
episode the opening merchant count, `mpri` and `mcap`. The trade ratios, late
tick and `no_ai` are already exported. Raise `FORMAT_VERSION` and
`kGameDataFormatVersion` together.

**6c. Trading.** Market statistics (needs a new per-good count of units offered),
the one-off order command (Classic only), the planner, claims.

**6d. Family decisions** and hiring, advances and licensing.

**6e. Building**, then **pathways**. `PathwayPlan` needs options for the cheaper
step along existing path, the larger search limit and refusing a partial route.

Classic state (shopping list, build queue, cooldowns, founded markets, claims)
is saved. Then Classic is offered and becomes the default. It follows the decoded
behaviour, including its fixed number of merchants and no canals.

## Records to keep up to date

With each stage: `documentation/opente-source-map.md`, spec-deviation 13 and the
placeholder row in [roadmap.md](roadmap.md), and the spec where the design
changes (the applying of commands above, if accepted).
