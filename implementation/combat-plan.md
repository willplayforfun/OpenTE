# Bandit encounters: implementation plan

Encounters for the player's merchants: signpost bandit forces, the encounter
window, and the signpost events that change them. Computer families' merchants
never meet bandits.

**Status: built (stages 0 to 5).** Left: the owner's comparison of the window
with the original. "Disable Combat" is a switch in the developer menu until
there is a preferences screen.

The behaviour comes from the research note `combat-re.md`. Its formulas, screen
rectangles and message keys are not repeated here. Anything listed as **open**
must be settled before the step that needs it; do not fill it in by guessing.

## Shape

| New | Job |
|---|---|
| `sim/combat.*` | signpost state, parties, odds, the battle, the four choices; no SDL, takes plain values and a `Random` |
| `sim/game_session.*` | rolls for an encounter, holds it until answered, applies what came of it |
| `gameplay/combat_controller.*`, `ui/combat_dialog.*` | the window, after the pattern of the advance pop-up |
| `tests/combat_test.cpp` | the rules, without game data or a window |

A merchant setting out on a crossing is where the roll happens. The clock is
held while the window is up, so the crossing does not run on.

## Before starting

The events work in progress adds `peril`, `force` and each episode's `bandits`
to the extractor. Start after it is committed and build on those fields; do not
add them twice.

## Stage 0: settle the last rules (research)

- The order of a merchant's guards. It decides which unit attacks which;
  OpenTE keeps guards by kind, with no order.
- The order of cargo in the parley sum. It matters only with Military Kickbacks
  or Famine Relief.
- How often the average price of a good is refreshed.
- Where a signpost's recovery counter starts.
- That the transporter a captured merchant gets is the one a hire starts with.
- What the window shows once resolved: which widgets go, and whether the unit
  strips show the losses.

## Stage 1: data and signpost forces

- Extract four constants from `data.game` into `config.json`: the parley factor
  (1.2), loot fraction (0.9), force value (10) and recovery ticks (30). Raise
  the game-data format version in both places.
- The art needs no extractor work: the window is under `a_ui/comb`, guard icons
  under `d_ui/guar`, bandit icons under `d_ui/band`.
- Load `peril`, `force` and `bandits`.
- Each signpost gets a chance, a current force and a base force; the current
  force drifts back to the base. All three and the counter are saved (save
  version raised).
- The signpost window shows the presence and force words.

Done when the signpost window matches the original's words in a few episodes.

## Stage 2: the rules, headless

- Bandit and guard parties, the group name.
- The battle, odds, parley, flee, abandon cargo.
- Loot to the bandits, ransom, winnings.

Tests cover each formula, the battle's targeting and movement as the note sets
them out, and the edge cases: no guards, no cargo, Persuasion, Leadership,
Escape Artist. Done when they pass.

## Stage 3: encounters in the game

- Roll on setting out; hold the encounter in the session and save it.
- Apply results: deaths, coins, the signpost's force, capture (orders, cargo,
  guards, ransom, transporter, place, message).
- A developer command forces an encounter on a chosen merchant.

Done when a forced encounter, answered by a developer command, leaves the game
in the right state for every outcome, and survives a save and load.

## Stage 4: the window

- Layout, odds words with the number in braces, result text and sounds.
- Parley (button, label and odds) is hidden when the bribe cannot be afforded.
- Abandon Cargo is hidden at sea signposts and with no cargo.
- Several encounters at once are shown one after another.

Done when the owner has compared it with the original.

## Stage 5: Increased Patrols and Raids

Needs the event scheduler.

- Scale the chosen signpost's chance and base force.
- On expiry restore the base force **first**, then the chance, so a patrolled
  route does not stay safe for good (decided by the owner; the original does).

## Also to update

`spec/simulation.md` "Bandit encounters", `implementation/spec-deviations.md`
item 12, `implementation/roadmap.md`, `spec/audio.md` (the four combat cues get a
caller), and the source map, including the patrol fix.

## Open

- Whether to add a "Disable Combat" setting now. OpenTE has no preferences
  screen to put it on.
- A screenshot of the original window, for stage 4.
