# Simulation

This document specifies the per-tick simulation: markets, demand and supply,
production, population, technology and events. The economy rules are exact:
they decide how the game feels, so implement them as written. A point marked
**Open** is not established; settle it before implementing it, do not fill it
in.

## Tick model

- The simulation advances in fixed **ticks** at `SIM_HZ = 2` (one tick per
  500 ms, at most 2 catch-up ticks per frame; see [overview.md](overview.md)).
  `SIM_HZ` is a config constant for modding ([modding.md](modding.md)).
- Each tick updates every market, then entities (movement, animation; see
  [entities.md](entities.md)). Events are checked every `tick` ticks of the
  episode (below).

All `rand` calls use the game's seeded PRNG. `trunc` rounds toward zero.

## Markets

The map starts with no markets; players build them.

### Per-market, per-commodity state

```cpp
struct MarketGood {
    float price;           // starts at the commodity's base price
    int   pool;            // coins waiting to be spent on this good by buildings
    int   workshop_want;   // coins' worth of inputs workshops want (reset each tick)
    int   merchant_want;   // coins' worth merchants want to buy (reset each tick)
    int   demand_cap_units;// sum of `dema` of the buildings here that demand it
    Queue sellers;         // one entry per unit offered; oldest sold first
    Queue buyers;          // each buyer at most once
    History prices;        // last 10 prices (config `price_history`)
};
```

A new good has `price = base`, everything else zero or empty. It becomes active
when its technology is available. `base` is `commodities.json.base`.

### Which buildings are in a market

A building belongs to at most one market, and only to one of its own region.

- A new market takes every building that has a tile in its radius and is not
  already in a market.
- A new building goes down the columns of its footprint in turn and joins the
  first market whose radius holds the tile.

### Tick order, per market

1. For every active good: `workshop_want = merchant_want = 0`.
2. In this order: merchants here sell; resource buildings produce; workshops
   produce; merchants here post what they want to buy; workshops post the inputs
   they want; buildings add demand.
3. Obsolete goods hand over their demand (below).
4. For each good with `trunc(price) <= pool`, add the *local consumer* to the
   buyers' queue.
5. Match buyers with sellers.
6. Update prices.
7. Record price history, then cap `pool <= demand_cap_units * price`.
8. Run the population check if the market's countdown has expired.

### Building demand

`episodes.json.demand[building][good]` is a pair: the **coins** added and the
**interval** in ticks. Each demanding building keeps a countdown per good,
starting at `interval`:

```cpp
if (countdown == 1) {
    good.pool += coins;
    countdown = max(1, trunc(good.price / base * interval));
} else {
    --countdown;
}
```

Dear goods are therefore asked for less often. Only goods that are available are
demanded.

### Obsolete goods

In `episodes.json.commodities[id].obsolescence`, `replaces` holds the good that
this good replaces and `removed_by` the good whose arrival removes this good.

- While new good N and the good O it replaces are both available, every tick N
  takes O's whole pool. Buildings go on demanding O, so the money ends up asking
  for N.
- If O names N as its remover, activating N removes O from the market, and O is
  no longer demanded.
- Once O's `inferior_to` good is available, buildings no longer count as
  demanding O for the market's demand cap or its demand arrow, and the demand
  window leaves it out. Their countdowns still add money for it.

### Merchants

A merchant affects a market only through the two queues.

**Selling.** Every unit held above the current order's target is offered in the
sellers' queue. It remains the merchant's until it is sold or the player drops
it, but takes no cargo space while on offer; the merchant is paid at the moment
of sale.

**Buying.** For each good on the order, `wanted = target - held`. If
`wanted > 0` the merchant joins the buyers' queue and
`merchant_want += trunc(price) * wanted`. A merchant buys even when the player
cannot afford it: money may go negative. A player short of money cannot build,
buy neutral production buildings or hire merchants.

**Order complete** when none of the merchant's units are still waiting for sale,
it holds nothing above the targets, every target has been bought, the cargo fits
the transporter, and the order's transporter and guards are in place or cannot
be had. A merchant of the local player that has waited more than 2000 ticks
(`game.mimp`) raises an "impatient" message, and the count starts again.

**Depot search.** A merchant whose transporter cannot reach the next order's
market goes round through markets with depots and signposts, by the shortest
such chain over any kind of network. Leaving each market it changes to the
fastest transporter for the best network linking it to the next place (rail,
deep sea, canal, road, trail, open ground, in that order), among those the
family can use whose depot is at the far end. It is not served at the markets it
passes through.

**Leaving.** The merchant takes its unsold units with it. A new route given by
the player starts at once, cargo aboard.

A merchant buys everything on its order as fast as it can, without waiting for
the goods it brought to sell, so it can hold more than fits in the cargo it will
leave with.

A merchant that leaves takes its unsold goods back. What does not fit is lost,
the cheapest goods (lowest base price) first. This includes a merchant sent
elsewhere in the middle of trading; one given a route that starts where it
stands keeps everything.

### Matching and sales

While there are both buyers and sellers, take the buyer at the front. Buyers who
are not served stay queued for later ticks.

- The **local consumer** (stands for the buildings' demand; one per good) buys
  one unit if `trunc(price) <= pool`, pays out of the pool, and rejoins while
  the pool still covers the price.
- A merchant or workshop buys one unit, pays `trunc(price)`, and rejoins while
  it still wants more.

The unit sold is the buyer's own if it has one on offer, else one from a seller
with the same owner, else the oldest. The seller receives `trunc(price)`. Sales
between different owners count toward trade statistics.

### Merchant abilities

| Ability id | Name | Effect in the market |
|---|---|---|
| 5 | Military Kickbacks | seller gets +20% on military goods, whoever buys, its own family included (bonus money; the buyer pays the plain price) |
| 6 | Famine Relief | seller gets +20% on food, likewise |
| 7 | Price Gouging | see below |
| 8 | Marketeering | each unit offered adds `trunc(price * 15 / 100)` to the pool, for goods dwellings demand |
| 9 | Honest Reputation | joins the buyers' queue ahead of merchants without it |

The percentages are the ability's bonus value. **Price Gouging:** when a unit is
offered, let `d = accumulated_demand / age + workshop_want + merchant_want +
pool` (`age` = ticks since the good became active). If `d / price` is at least
the number of units on offer, the merchant is paid 25% of the price at once.
`accumulated_demand` grows each tick, after the price update and before the pool
is capped, by `(pool - pool_at_tick_start) + workshop_want`. When that change
has been zero for 500 ticks in a row (`game.tune.ddro`), it resets to 0.

### Price update

`N` = units in the sellers' queue; `half = base / 2` (integer division).

```cpp
if (N > 0) {                       // unsold supply: price falls
    float f = price > base ? PSFT : PSFA;
    float p = price * (1 - f * N * 0.01f);
    price = p < half ? half : p;
} else {                           // nothing waiting for sale
    int sum = pool + workshop_want + merchant_want;
    if (sum <= 0) return;
    float ratio = T > 0 ? (T + dwellings) / (2.0f * T) : 1.0f;
    float d = (base / price - (rand() % 701) / 1000.0f)
              * (sum / price) * ratio * 0.01f;
    float f = ((price <= base) == (d < 0)) ? PSCA : PSCT;
    float p = price * (1 + f * d);
    price = (d < 0 && p < half) ? half : p;
}
```

`dwellings` is this market's dwelling count; `T` is the largest dwelling count of
any market, recomputed every tick.

## Production

### Cost and profit

All `base / 2` are integer halves; `T` is as above, taken as 1 if not positive.

```cpp
int margin = base(output)/2 - sum(qty * (base(input)/2));
int cost   = trunc(margin * (2*T + dwellings) / (2.0f*T));

bool profitable(float rfuz) {
    int x = sum(qty * trunc(price(input))) + cost;
    float r = uniform(0, rfuz);            // 0 when rfuz == 0
    return trunc(price(output)) > x + trunc(x * r);
}
```

### Production time

Set when a unit is started, so dear goods are made faster:

```cpp
ticks = trunc(rate * base(output) / trunc(price(output)));
```

`rate` is the recipe's production time (`episodes.json.commodities[id].rate`).

### Workshops

A workshop has a recipe slot for each available good it makes. Each slot has an
**on** flag, a **halted** flag (strike), a countdown and the inputs still
missing. A new slot is off, with a countdown of 0 and the whole recipe missing.
A slot switching on starts its countdown unless some of the last one remains.

- A running slot's missing inputs are bought at market price through the buyers'
  queue; each adds `price * qty` to `workshop_want`. The workshop stands in a
  good's queue once, and gives each unit it buys to the slot that has waited
  longest for that good; a slot still needing more waits again.
- A unit is complete when the countdown has run out and no input is missing. The
  owner is charged `cost` and the unit is offered for sale.
- A workshop the local player does not own then starts the next unit if
  `profitable(0)`, and otherwise switches off and stops asking for inputs. It
  switches back on when `profitable(0)`.
- The local player's slots are controlled by three buttons each: **active** (on,
  and stays on regardless of profit; refused outside a market radius),
  **automatic** (follows the rule above) and **off**. Setting a line active
  leaves its countdown as it is, so a line that never ran finishes as soon as its
  inputs are in. An automatic line of the player's follows the rule above, too.
  The lines of a production building the player buys or builds start on
  automatic.
- Lines, their settings and the building's money stay with the building while it
  is in no market.
- An unowned workshop can be bought for half its build cost, wherever it stands.

### Resource buildings

Farms, mines and other resource buildings cannot be owned.

A new one is off. On each finished unit `cost` is charged and the unit is offered
for sale. The building continues if `profitable(rfuz)`, or else if its good's
price has risen over the price history (newest above oldest); otherwise it
stops. A stopped one restarts under the same test. `rfuz = 0.2`.

### Building money

Every workshop and resource building has its own cash total. Costs and sale
money are added to it, and also to the owner's money if the building has an
owner. An unowned building therefore changes no player's money.

## Population

Each market checks every 126 ticks (the countdown, `population_interval` = 125,
is tested before it is lowered). Over the goods in `demand.dwel` that are active,
in commodity-id order:

```cpp
value = base / trunc(price) * (min(sasf * N, sasm) + 1);   // sasf 0.2, sasm 1.0
```

While adding these up, remember the smallest, and the running largest together
with the one it last displaced. Then:

1. If the smallest is not food, drop it.
2. Count the largest as the one it displaced (not necessarily the true second
   largest). If it displaced none, drop it.

`ratio` is the sum over the count, or just the sum if the count is 0.

- `ratio > growth_threshold`: add two dwellings.
- `ratio < decline_threshold`: remove one random dwelling.

So a town grows when what its people want is cheap and in surplus.

When the count rose or fell, a sound plays at the market. The first dwelling lost
in a game also gives the tip `uist.mess.ldwe`, whoever's market it is (see
[ui.md](ui.md) "Game play tips").

### Placing a dwelling

1. Centre = mean position of the market's dwellings, or the market's position if
   it has none.
2. Pick a random tile within the market's radius, then move it toward the centre:
   `site = (1 - dens) * tile + dens * centre`, `dens = 0.55`.
3. Use `site` if it can be built on, is within the radius and is empty.
   Otherwise remember the picked tile as a fallback if that tile is free, and try
   another until none is left.

Each coordinate of `site` is `trunc(v + 0.5)`. The house is the market culture's
dwelling with a random one of its four facings. Running events apply to it.

## Advances

- An advance comes due at tick `available_at_tick` once its prerequisites are
  held. While a prerequisite is one family's alone, only that family and its
  licensees can go further.
- A free advance is then everyone's. A paid one goes on sale.
- The first buyer of an advance with `extra.excl` > 0 has it alone for that many
  ticks, after which it is free to all; with 0 a purchase frees it at once.
- While one family has it alone, it may offer licences. The fee, paid to that
  family, is the cost times the share of the exclusive time left, in whole
  twentieths.
- A family can build what its advances bring (dwellings need none). A pathway
  type can be laid once any family has its advance.
- Unowned buildings that an advance brings appear when it first comes into use
  ([world-and-maps.md](world-and-maps.md) "Starting buildings").
- Advances free and due on the first day are held, and paid ones on sale, when
  the game starts.

## Episodes & events

An **episode** (`epis.<id>`) defines the map, the available commodities,
buildings and technologies, the starting conditions and its economy settings.

### When events start

Events are checked every `tick` ticks.

- **Historical** events are the episode's list (`year`, `type`, `target`,
  minimum and maximum length); each starts on the check whose new year equals
  its year.
- **Random** events are drawn from the episode's list of event types, only on a
  check where no historical event started. `chance` begins at 1. An event starts
  if `rand() % 100 < chance`; if not, `chance = min(chance + 1, 5)`. The type is
  random but never the previous one, and `chance` returns to 1.
- Length in ticks: `(min + roll * (max - min)) * tick`, `roll` uniform in (0, 1].

### Effects

"Demand" is the coins a building adds per interval (truncated after scaling);
intervals do not change. When an event ends, restore the coins and reapply the
events still running. `spec` and the multipliers come from the event type's
record.

| Type | Effect |
|---|---|
| `warr` war | all demand x `spec` |
| `shor` shortage | demand for one good x `spec`; units of it offered by unowned buildings are removed |
| `amba`, `binv`, `civi`, `mobi`, `outb`, `plag` | demand for one kind of good is scaled. Use the first that applies to the good: `food` (food), `luxd` (luxury), `medd` (medicine), `mild` (military) |
| `cwar` civil war | removes `spec` (20%) of dwellings |
| `icon` iconoclasm | religious buildings add no demand |
| `stri` strike | workshops halt |
| `fami` famine | resource buildings making food take `spec` times as long |
| `blig` / `quak` / `typh` | farms / mines / water buildings halt |
| `patr` / `raid` | the signpost's bandit force and chance of an encounter x `spec` (a patrol leaves none), while it lasts |

### What an event hits

An event that scales `luxd`, `medd`, `mild` or `food` needs an available good of
each such kind, or it does not start.

The type's scope is a market (`outb`, `stri`, `amba`), a signpost (`patr`,
`raid`) or a region (all others). A historical event's target names the region
(or signpost); a market-scope one picks among that region's markets. A random
market-scope event picks among all markets.

Markets are drawn in random order. `outb` takes the first. `amba` takes the
first with at least `spec` dwellings, `stri` the first with at least `spec`
workshops; failing that, the one with the most.

A random region-scope event draws regions until one qualifies (none: no event):

| Type | The region needs |
|---|---|
| `icon` | an active religious building |
| `blig` | an active farm |
| `quak` | an active mine |
| `typh` | an active water building |
| `fami` | no regional condition (a food good must be available) |
| `shor` | a good to be short of: a random available good with inputs, one of which the region supplies |
| `binv` | no regional condition (bandits must be about; see "Bandit encounters") |
| others | nothing |

A random signpost event draws signposts until one has bandits; if bandits are not
about, there is none.

## Bandit encounters

A merchant of the player's setting out from a signpost may meet bandits. The
clock stops and the player chooses to fight, parley (pay a bribe), flee or
abandon the cargo. The rules are in `sim/combat.*` and `sim/encounters.*`.

- Bandits are about only with combat on (one of the game's preferences), an
  episode that has land bandits and more than one region.
- Each signpost has a force, which starts at the episode's figure, grows with
  what the bandits take, drops with each one killed and drifts back a step at a
  time. The episode's chance figure, changed by patrols, raids and invasions,
  is the percent chance of an encounter; at no force there is none.
- The party is bought from the force: boats' signposts get the sea types.
- A fight is fought out at once. Parley, flight and abandoning are one roll
  each. The odds shown for a fight are a guide, not its real chance.
- Parley is not offered when the bribe cannot be paid, nor abandoning with no
  cargo or at sea.
- A beaten merchant loses cargo and guards, pays a ransom and is back beside the
  headquarters with the cheapest off-road transporter.

## Scoring

A family's total is its **wealth** plus its **special** points, each rounded
after multiplying by the episode's `wealth_weight` or `victory_weight`.

**Wealth**: money; each merchant's transporter at its full cost; the hire fees
of the first N merchants of the episode's list, N being the number hired; half
the build cost of every building owned except dwellings and depots; and goods.
A good's value is its price averaged over all markets (those without it count
nothing). A unit on offer counts that value plus the carrier's kickbacks on it;
a unit merely carried counts only the kickbacks.

**Sales that count.** A unit a family sells to anyone outside the family is
worth the market's price, without bonuses. Each unit remembers the region it was
made in, through resales; a merchant offers, or throws away, its latest first. A
sale is "imported" when that region is not the market's.

**Special points** (`sim::Bonus`):

| Episode | Points |
|---|---|
| `ep02`, `ep09` | dwellings of all the markets in the home region |
| `ep03`, `ep14` | dwellings of the largest market in the home region |
| `ep04` | imported sales |
| `ep05` | dwellings of markets outside home that the family built |
| `ep06` | sales of military goods |
| `ep07` | imported sales in Rome |
| `ep08`, `ep12` | sales of the listed luxuries in the two listed regions |
| `ep10` | sales of military goods and medicines in the home region |
| `ep11` | regions where no family has sold more (ties count) |
| `ep13` | sales of the listed luxuries made or sold in Zanzibar |
| others | none |

**Rank**: `min(total / rank + 1, 100)`, at least 1.

**End of the episode.** When the year `end_year` is over the game pauses on the
High Scores screen. It can be continued; it does not end again. Five scores are
kept per episode; a new one must beat the lowest of five, and ranks behind its
equals.

## Computer players

How computer players trade and build is **deferred**; see
[opponent-ai.md](opponent-ai.md). The episode's `trade_ratio` values belong to
their trading and play no part in market rules.

## Economy constants

| Constant | Value | Meaning |
|---|---|---|
| `psca` / `psct` | 0.04 / 0.06 | price step when no unit is on offer |
| `psfa` / `psft` | 0.04 / 0.08 | price fall per unit on offer, below / above base |
| `rfuz` | 0.2 | random profit margin for resource buildings |
| `sasf` / `sasm` | 0.2 / 1.0 | surplus weight in the population check |
| `dens` | 0.55 | pull of new houses toward the centre |
| population interval | 125 ticks | |
| price history | 10 entries | |

`growth_threshold` and `decline_threshold` are per episode.

## To confirm in the running game

- A good nobody offers and houses want rises in price; with unsold units waiting
  it falls, never below half the base price.
- A producer works faster when its good is dear.
