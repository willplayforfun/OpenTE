# Game flow plan

Steps 1-4 are implemented (2026-12-26); 5-7 are not. Sources for every behaviour are in the
RE project's `game-flow-re.md`. Anything listed under "Needs the owner" is not
to be guessed.

## Shape

```
App
 +- MainMenuScene            (menu)
 +- NewGameScene             (episode list, then family and colour)
 +- unique_ptr<GameSession>  (null until a game starts)
 +- unique_ptr<GameplayScene>  view over the session; kept alive behind the menu
```

`sim::GameSession` (no SDL): episode id, `World`, tick, year, speed, whether it is
paused, players (family name, colour, money; technologies later). All game
state goes here so that save/load has one thing to serialize. Camera, open
windows and build mode stay in the view.

## Steps

Each one ends playable.

1. **Session and Resume.** Move game state out of `GameplayScene`; keep the game
   alive behind the menu; enable Resume; Escape pauses; "Abandon Game
   Confirmation" before starting another game.
2. **Episode data.** Extractor exports `star`, `endy`, `tick`, `late`, `newg`,
   `noai`, `vict`, `weal`, `itra`, `ltra`, the `epis.blur.*` strings and `play`
   (family, start region, `xcoo`, `ycoo`, `medi`).
3. **Clock and calendar.** Fixed 500 ms tick scaled by the speed menu, pause,
   date in the top bar from `uist.misc.dat0`/`dat1`. This is also the tick loop
   Stage 4 needs.
4. **New Game screens.** Episode list (in `newg` order, Cancel/Info/Select),
   then family and colour (Cancel/Begin). Layout from `TNewGame`. No difficulty
   choice; every family starts with `medi` money.
5. **Episode end.** Game Over after `endy`, High Scores screen, Continue Game.
6. **Scores.** Wealth and special conditions. After Stage 4/5, since wealth
   counts goods, merchants and transporters.
7. **Save/load.** Later (Stage 8), unless the owner wants it sooner.

## Settled with the owner (2026-12-26)

- One difficulty per episode, so no difficulty selector.
- New games run at 1x; Resume keeps speed and pause state.
- New Game and Load Game during a game ask "Abandon Game Confirmation"; Quit
  asks "Quit Game Confirmation".

Also settled (2026-12-26):

- A new game opens centred on the chosen family's headquarters.
- Confirming "Abandon Game" ends the old game at once; cancelling out of New
  Game then returns to the main menu with nothing to resume.
- Escape on the New Game screens does what Cancel does. The mouse wheel does
  nothing. Double-click does nothing, except (owner, 2026-12-27) that on the
  selected episode it does what Select does.

## Ownership flags (done)

Headquarters and workshops fly the owner's colour; see the RE project's
`flags-re.md`. Only the headquarters of families in the game are placed; other
families' and unowned ones are not there at all (owner, 2026-12-26). Flags wave
at half the script's rate (owner's choice; the original is slower than the
script suggests).

Left for Stage 4: a workshop's flag waves while it is producing
(`GameplayScene::render_flags` draws it hanging).

## Left out of steps 1-4

- Nothing happens after `endy` yet (step 5); yearly events and `itra`/`ltra`
  have no consumer yet.
- Load Game and Tutorial do nothing.
