# Opponent AI

Computer families that compete for the same markets as the player.

**Status: partly built.** Family setup and what surrounds the Modern AI's decisions
exist; the decisions themselves and the Classic AI do not. The Trader, Investor,
personality and judgement settings below are a proposal still to be settled.

## Two kinds of opponent

Each computer family is one of two kinds, chosen per family. A game can mix
them.

| | Modern | Classic |
|---|---|---|
| Plays | exactly like a human opponent | its own simpler way, with its own rules |
| Trades by | routes | one-off orders |
| Merchants | hires as it sees fit | keeps its opening number |
| Bandits | meet its merchants | never do |
| Difficulty | chosen per family | none |
| Personality | one, "Standard" | none |

## Choosing opponents

In single player, you pick your own family and colour on New Game's family
selection screen. Its Options panel has a button that opens a full panel for
setting each opponent. A multiplayer game is set up on screens of its own, not
designed yet.

- Every other family of the episode is set to **Modern**, **Classic** or **None**.
- A Modern family also has a **difficulty**: Easy, Medium or Hard.
- Kind, difficulty and personality are fixed once the game begins, and are
  saved with it.
- Episodes marked `no_ai` have no opponents, and nothing can be added.

### Default opponent

The player's settings hold a **default opponent**: None, Classic or Modern, with a
difficulty for Modern. It is Classic until changed, and is set in the main menu's
Options. There is no separate option to
turn opponent families off; choosing None does that.

- **Single player:** every other family that the episode would fill with an
  opponent starts at the default. Each can then be changed.
- **Multiplayer:** the other families start empty, open for players to join.
  When the host adds an AI to one, it starts at the host's default.

The host sets up the computer families and everyone in the game's lobby sees the
settings.

## What you see of a rival

- Its merchants are on the map. They cannot be clicked.
- A market shows that they are there.
- They appear in the market's buying and selling queues.

## Shared foundation

Both kinds are controllers behind the same interface as a human.

```
PlayerController            human UI, network client, Modern AI or Classic AI
   ^ PlayerView             read-only state, and events for this family
   v Command                serialisable, carries the family number
GameSession                 validates and applies at a tick boundary
```

- **Command**: one value per action: hire, move a merchant, save or delete a
  route, embark, clear orders, change transporter, drop cargo, build, lay a
  pathway, upgrade a market, buy a workshop, set a production line, buy or
  offer an advance, choose an ability, answer an encounter.
- **Result**: every command is accepted or refused with a reason. A refusal is
  normal (someone else got there first).
- **PlayerView**: what the screens can show this family: markets with their
  prices, stocks and queues, buildings and owners, merchants on the map, its
  own money, routes, merchants and advances. Rivals' routes and plans are not
  in it. A snapshot sent over a network and the view the AI reads are the same
  structure.
- **Enforcement**: the AI code lives in its own library that links against the
  command, view and data types, and not against `GameSession`. A shortcut then
  fails to compile.
- **Randomness**: each AI has its own seeded generator, so that adding a rival
  does not change what the simulation rolls.

The human UI moves to commands too. A path that only the AI uses would drift.

`GameSession` is built around one human family: hiring, routes, advances,
upgrades and workshop purchases act on it implicitly, and pending questions
stop the clock for everyone. All of these have to take a family number, routes
have to be per family, and questions have to wait per family.

## Modern opponents

A Modern family is another player. Everything a human can do, it can do, and
nothing else.

1. **Same interface.** It reads the `PlayerView` and sends the commands a
   remote player would send.
2. **Same rules.** Prices, costs, bandits, advances, questions and waiting
   times apply to it as to a human.
3. **Difficulty changes judgement, not rules.** No hidden money, goods, speed
   or information.
4. **Profit is the motive.** A rival is a competing business, not a saboteur.
5. **Human pace.** It is limited by a **reaction time** (from something
   happening to its first action on it) and by **actions per minute** (one
   command is one action). Both are measured in real time, whatever the game
   speed or frame rate, and its reactions and planning stop while the game is
   stopped.

It has three parts over one memory. Each does a bounded amount of work per
tick, and families are staggered, so cost does not grow in spikes. The memory is
saved with the game, so that loading does not change how a rival behaves.

### Observer

Keeps a short history of what the view showed: price over base price per good
and market, how fast a price recovers after a sale, what rivals' merchants
have been selling where. It smooths noise and spots trends without knowing
anything a player could not have written down.

### Trader

Runs when a merchant has nothing worth doing, and re-checks working routes now
and then.

- A candidate is a source, a good, a destination, a transporter and, if it
  pays, a load for the way back.
- **Score = expected net coins per tick of the merchant's time**, counting the
  trip to the source, waiting in the buying queue and transporter cost, less
  expected bandit losses.
- The expected price includes **the merchant's own effect on it**, and that of
  the family's other merchants already heading there.
- A candidate below the minimum rate is rejected. An idle merchant is better
  than a losing one.
- **Claims**: a family does not send two merchants after the same surplus.
  Claims are private to the family.
- The result is an ordinary route. It is replaced only when another is clearly
  better, or its real earnings fall well short of the estimate.

### Investor

Every so often, weighs every way of spending money against each other: hire a
merchant, buy or license an advance, offer a licence, buy or build a workshop
or farm, raise a market, found a market, put up a demand building, lay a
pathway or canal.

- Each option gets a cost and an expected gain in income per tick. It is ranked
  by **payback time**, and nothing is done if none pays back within the
  family's horizon.
- **Shortage**: where goods sell far above base price, follow the recipe back
  and invest in the **weakest link** of the chain.
- **Glut**: where the family's goods are cheap, create demand (a demand
  building, population through food) or carry them further.
- **Reserve**: keep cash for working capital. Spend only what leaves the
  reserve intact.
- **One project at a time**, finished or given up before the next is chosen.
- A failed or refused action is not tried again for a while.

### Personality

There is one personality, **Standard**. More may come, so the design leaves
room for them:

- A personality is a named set of weights kept in data, which the Trader and
  Investor read instead of fixed numbers (trade against industry, how far
  afield, risk, interest in monopolies and licences).
- Each Modern family records which personality it has, in the game settings and in
  saves.
- The family screen offers no choice until there is a second one.

### Difficulty

**Difficulty** changes only:

| Setting | Easier | Harder |
|---|---|---|
| Reaction time | slow | fast |
| Actions per minute | few | many |
| Candidates examined | few | many |
| Error added to estimates | large | small |
| Own price effect and backhauls | ignored | used |
| Investment horizon | short | long |

## Classic opponents

A Classic family behaves as described here and has no settings. Its numbers
come from the game data: `tune` and `uber` settings, and each episode's
opening merchant count, trade minimums, late tick, preference bonus (`mpri`)
and founded-market limit (`mcap`). The extractor does not yet export all of
them.

### Rules that differ for a Classic family

- Bandits never meet its merchants.
- Its merchants take one-off buy and deliver orders, not routes. The command
  for this is accepted only from a Classic family.
- Classic families do not crowd each other's trades: when one claims a trade,
  the others stay off it for a shorter while.

### Behaviour

#### Opening

It hires the episode's opening number of merchants, plans a food market, and
notes the non-food goods that dwellings want (its **shopping list**). When an
advance comes into use, dwellings' goods that needed it join the list.

#### Family decisions

Every 120 ticks, families staggered:

- With no merchants it hires one, if it has twice the cost. Otherwise it queues
  one thing to build. It never grows past its opening number.
- It buys at most one advance, the first on sale that it can pay for.
- It offers for licence every advance that it alone holds.

#### What it builds

Goods are judged by price over base price; dwellings' goods count 1.1 times,
foods 1/1.1.

- While the shopping list has goods: the producer of its dearest one.
- Else, if dwellings' non-food goods average above base price: the weakest
  link in the production chain of the dearest good, counting its own and
  unowned producers.
- Else: a demand building whose goods are at least 15% cheaper than the
  dwellings', or failing that a food market.

The same item is not queued again for 240 ticks. One family's queue is worked
per tick.

It spends whatever it has: an action needs only its price. It obeys the
ordinary placement rules, builds, raises markets, and buys and offers advances.
It never buys a workshop and never sets a production line.

It works first in the regions where most of its merchants are based (home
counts 3 extra), near the average position of its merchants there (the
headquarters counts 3 times).

**A kind of building.** In each such region (every region, for raw resources):

1. Take those of this kind that stand outside any market. For one near its
   merchants, raise a nearby market until it takes the building in. If that
   cannot be done, found a market that does, at the smallest tier that catches
   the most of them; a raw resource is worth a market only if it catches two.
2. Raw resources are never built.
3. Otherwise build it on a random legal tile of the nearest market that has
   none.

A new market goes at the centre of the unserved buildings around, away from
served ones, or on the nearest legal tile to that.

**A food market.** For unserved food producers: raise the market that would
take in the most producers and kinds of food, to the smallest tier that does.
Else found one where `2 x producers x kinds + up to 2 other buildings` is
highest.

**At home.** A headquarters in no market gets a trading post beside it.

#### Pathways

When its merchant sets off between two markets, or finishes waiting at one, it
asks for one better link between them, unless they already have one: rail, else
sea port, else river dock, else road (trail if roads are unknown). It never
digs canals. Trips from headquarters do not count. A link is planned over
several turns and is not retried for 200 ticks if it fails.

It pays for trails, roads and rail at the same price as the player. A leg it
cannot pay for in full is not laid, and the link counts as failed.

- A link to another region goes through the signposts, a leg in each region.
- A port or dock link needs only the depots.
- A road, trail or rail leg is routed like the player's construction, with the
  same turn costs and bridges, except that a step along path of that kind which
  already exists costs a fifth, the search may cover the whole region (at least
  500 nodes), and a partial route is not built.
- Each end without a building gets its depot (caravansary once known, station,
  port or dock), if the family can pay. At a market with no such depot, the site
  is the legal tile nearest the far end.
- If there is no direct route, it goes through a market already connected, or
  founds a trading post partway and links through that.

#### Trading

One idle merchant is planned per tick, across all Classic families, the longest
waiting first; a merchant is planned at most once in 10 ticks.

The market figures it uses are refreshed every 10 ticks and are relative to the
average market for the good:

- `supply`: the mean of units on sale now, and units offered per tick since the
  good appeared;
- `demand`: the mean of money wanting the good now, and demand built up per
  unit of price and tick.

**Buying** (empty-handed). The value of a trade is
`supply(source) x demand(destination) x price difference`. For a household good
bought at a market the family founded it is
`supply x max(demand, 1) x price difference x (1 + mpri)`. Values of 5 or less
are ignored. In order of value, stopping below the episode's trade minimum and
skipping claimed trades, it takes the best `value / travel ticks` (to the
source, then to the destination) above that minimum, looking at 8 more after
the first. The load is filled unit by unit with the best goods for that pair;
each unit taken lowers that good's supply and demand figures, so loads mix. The
trade is claimed for 45 ticks by the family and 15 by other Classic families.

**Selling** (carrying). Each destination scores the sum over goods carried of
`units x demand² x price / (supply x travel ticks)`, or
`units x max(demand, 1)² x price x (1 + mpri) / (supply x travel ticks)` for a
household good at a founded market. It goes to the best above the trade
minimum, first topping up from its own unsold goods.

**Abilities.** Of two on offer it takes the better ranked.

### Not yet established

Do not fill these in by guesswork.

- Tie-breaks between equally good buildings, depot sites or spots.
- Which connected market a detour uses, and where a partway trading post goes.

## Testing

The AI needs no screen, so games can be run headless at full speed with every
family computer-controlled. A headless run counts the real time it stands for at
a chosen game speed, so that reaction time and actions per minute still apply. Record money over time, idle share of merchants,
losing trades, refused commands and buildings never used, for several seeds per
episode. A change to the Modern AI is judged on these.

## Build order

1. Commands and `PlayerView`; the UI uses them.
2. More than one family in the simulation: per-family routes, hiring, advances
   and questions.
3. Family setup on the selection screen and the default opponent setting, with
   rivals that exist and do nothing.
4. Modern: the trader.
5. Modern: the investor (hiring and advances first, then workshops and markets,
   pathways last), then difficulty and the headless runner.
6. Classic: trading and family decisions, then building, pathways last. Until
   it exists it is not offered, and a default of Classic gives Modern.

## In multiplayer

- A question put to a family (a graduation, a bandit encounter) holds only the
  merchant concerned. The clock runs on for everyone.
- Computer families have no say in the game speed.
