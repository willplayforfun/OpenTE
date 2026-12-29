# Merchants: implementation plan

Hiring, routes, travel and trade for the player's merchants. Computer families'
merchants are not part of this plan.

The behaviour comes from the research notes (`merchants-re.md`,
`merchant-screens-re.md`, `economy-re.md`). Screen rectangles and fonts are
there and are not repeated here. Anything listed as **open** must be settled
before the step that needs it; do not fill it in by guessing.

## Shape

| New | Job |
|---|---|
| `sim/merchant.*` | the merchant, its cargo, orders and abilities; no SDL |
| `sim/route.*` | a family's named routes and their checks |
| `world/travel.*` | path search and movement speed |
| `ui/merchant_panel.*`, `ui/route_panel.*` | the side panels |

`Economy` already has the two queues, the own-unit / same-family / oldest rule
and `merchant_want`. Merchants join those queues; they need buyer and seller
numbers that cannot clash with building numbers.

Merchants move on game-clock time (one step every 62 ms), not on the 500 ms
economy tick, so `GameSession::advance` drives both.

## Stage 1: data (built)

- Extract `tran.anim`, `tran.foll`, `tran.fosp`, the unit sprites (all
  transporters, four colours, eight directions) with anchors and smoke offsets,
  the roster and route panel art, and `data.game.tdep` (0.10).
  `merchant_impatience_ticks` is already extracted.
- Raise the game-data format version in both places.
- A merchant uses the colour set of their family's flags.

Done when the extractor writes them and the game loads them.

## Stage 2: hiring (built)

- Three candidates: the first three unused names of the episode's list. The
  price depends on how many have been hired, not on who is picked.
- A hire starts at the headquarters with the cheapest off-road transporter and
  its ability.
- Merchants panel: the hire view, with the two refusal messages.
- Draw the merchant standing.
- The tile is drawn at random from the ring round the headquarters, clear
  ground first.
- The merchant walks out to that tile.
- The picked candidate is marked with a green row.

Done when a hired merchant stands by the headquarters and the money is right.

## Stage 3: travel (built)

- Path search per type: off-road, trail, road, rail, canal, deep water, each
  with its own steps and costs (`spec/entities.md`).
- Speed per tile entered, with the terrain and ability bonuses, capped at 100;
  speed x 0.06 tiles per second.
- Walking animation and direction; boats draw 6 tiles earlier.
- Entering and leaving a market, depot or signpost, including travel between
  regions.
- A merchant inside a market, depot or signpost is not drawn.
- A transporter that cannot reach its target stays put; changing transporter on
  the way is stage 6.
- Orders that name a place (stage 4) need the place's arrival tile.

Done when a merchant sent from a developer command crosses the map by each kind
of network at the right speed. This command is a test aid only.

## Stage 4: trading (built)

- A route is a named list of stops (market, transporter, target cargo, guards).
  Following it queues one trade order per stop and then itself again, so edits
  apply from the next lap.
- At a market: change transporter and guards, sell everything above the
  targets, buy everything below them.
- Units on offer take no cargo space. A merchant buys even without the money.
- Complete when nothing is waiting to sell and every target is met within
  capacity; the impatience message after 2000 ticks.
- Trading abilities (kickbacks, relief, gouging, marketeering, reputation).
- Leaving takes unsold units back; over capacity, the cheapest goods are lost
  first.
- Unreachable next market: orders are cleared with the abandoning message.

Done when a merchant on a two-stop route moves goods and both markets' prices
react.

## Stage 5: route editor and merchant views (built, layouts not yet checked)

This makes the feature playable.

- Route editor: name, route list, New / Save / Delete, the stops, the stop's
  market goods (left click adds, right click removes; clicking a stop's cargo
  icon removes).
- New stops: the first has no transporter until its market is picked, then the
  first valid one. Later stops keep the previous transporter if valid. New stops
  carry nothing. The market list opens at once, with `* Remove this Stop *` on
  all but the first; if no market is valid the add fails with a message.
- Save checks in the order the notes give.
- Single-merchant view, Embark, Clear Orders, Orders.
- The roster view, with goods, guards, earnings and reset, and the route and
  action boxes' clicks.
- **Open:** what clicking a merchant on the map does; screenshots to check the
  layouts.

Done when a game can be played from hire to profit with no developer command.

## Stage 6: transporters, depots and guards (built, checked by the owner)

- Only transporters whose technology is known and whose depot is in the market.
- Changing costs `new - (old - trunc(old * 0.10))`; the merchant moves to the
  depot building.
- When the current transporter cannot reach the next market, go through depots,
  changing at each to the fastest usable transporter for that leg.
- Hiring and dropping guards to match the order, each costing twice the listed
  cost.
- The chain chosen is the shortest by distance, over every kind of network.
  Where no transporter to be had can make one of its legs, the merchant gives
  up the route.

The route editor offers only markets the stop's transporter reaches directly, so
a water leg of a route is still a ship's. The depot search is for a merchant who
is somewhere its transporter cannot get out of, for example one sent on foot to
a route that starts overseas.

## Later

Train wagons and smoke, gaining abilities, bandits, dismissal, "Move Now",
family colours on the panels, computer merchants. Each needs research first.
Running costs: none has been found, and they have not been searched for.
