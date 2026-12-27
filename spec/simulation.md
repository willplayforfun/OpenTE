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
when its technology is available. `base` is `commodities.json.base_price`.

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
**interval** in ticks. (The JSON keys are currently `weight` = coins and
`amount` = interval; see [data-model.md](data-model.md).) Each demanding
building keeps a countdown per good, starting at `interval`:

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

In `episodes.json.commodities[id].obsolescence`, `superseded_by` holds the good
that **this good replaces** and `removed` holds the good whose arrival **removes
this good** (the key names are misleading; see data-model.md).

- While new good N and the good O it replaces are both available, every tick N
  takes O's whole pool. Buildings go on demanding O, so the money ends up asking
  for N.
- If O names N as its remover, activating N removes O from the market, and O is
  no longer demanded.

### Merchants

A merchant affects a market only through the two queues.

**Selling.** Every unit held above the current order's target is offered in the
sellers' queue. It remains the merchant's cargo until it is sold or the player
drops it; the merchant is paid at the moment of sale.

**Buying.** For each good on the order, `wanted = target - held`. If
`wanted > 0` the merchant joins the buyers' queue and
`merchant_want += trunc(price) * wanted`. A merchant buys even when the player
cannot afford it: money may go negative. A player short of money cannot build,
buy neutral production buildings or hire merchants.

**Order complete** when none of the merchant's units are still waiting for sale,
it holds nothing above the targets, every target has been bought, the cargo fits
the transporter, and the order's transporter and guards are in place or cannot
be had. A merchant waiting a long time raises a message (**Open:** how long).

**Leaving.** The merchant takes its unsold units with it. A new route given by
the player starts at once, cargo aboard.

**Open:** whether units on offer still occupy cargo space. If they do not, a
merchant can buy into that space and then lack room for the unsold units.

### Matching and sales

While there are both buyers and sellers, take the buyer at the front:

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
| 5 | Military Kickbacks | seller gets +20% on military goods (bonus money; the buyer pays the plain price) |
| 6 | Famine Relief | seller gets +20% on food |
| 7 | Price Gouging | see below |
| 8 | Marketeering | each unit offered adds `trunc(price * 15 / 100)` to the pool, for goods dwellings demand |
| 9 | Honest Reputation | joins the buyers' queue ahead of merchants without it |

The percentages are the ability's bonus value. **Price Gouging:** when a unit is
offered, let `d = accumulated_demand / age + workshop_want + merchant_want +
pool` (`age` = ticks since the good became active). If `d / price` is at least
the number of units on offer, the merchant is paid 25% of the price at once.
**Open:** exactly how `accumulated_demand` builds up.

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

`rate` is the recipe's production time (currently exported as the output's
`amount`).

### Workshops

Each recipe slot has an **on** flag, a **halted** flag (strike), a countdown and
the inputs still missing.

- A running slot's missing inputs are bought at market price through the buyers'
  queue; each adds `price * qty` to `workshop_want`.
- A unit is complete when the countdown has run out and no input is missing. The
  owner is charged `cost` and the unit is offered for sale.
- A workshop the local player does not own then starts the next unit if
  `profitable(0)`, and otherwise switches off and stops asking for inputs. It
  switches back on when `profitable(0)`.
- The local player's slots stay as the player set them, except slots set to
  manage themselves, which follow the rule above. **Open:** how a slot is set to
  manage itself.

### Resource buildings

Farms, mines and other resource buildings cannot be owned.

On each finished unit `cost` is charged and the unit is offered for sale. The
building continues if `profitable(rfuz)`; otherwise it stops unless its good's
price has risen over the price history. A stopped one restarts under the same
test. `rfuz = 0.2`.

**Open:** with no owner, who pays `cost` and receives the sale money.

## Population

Each market checks every 125 ticks. Over the goods in `demand.dwel` that are
active:

```cpp
value = base / trunc(price) * (min(sasf * N, sasm) + 1);   // sasf 0.2, sasm 1.0
```

Replace the largest value with the second largest. If the good with the smallest
value is not food, drop it. `ratio` is the mean of what remains.

- `ratio >= growth_threshold`: add two dwellings.
- `ratio < decline_threshold`: remove one random dwelling.

So a town grows when what its people want is cheap and in surplus.

### Placing a dwelling

1. Centre = mean position of the market's dwellings, or the market's position if
   it has none.
2. Pick a random tile within the market's radius, then move it toward the centre:
   `site = (1 - dens) * tile + dens * centre`, `dens = 0.55`.
3. Use `site` if it can be built on, is within the radius and is empty.
   Otherwise remember the picked tile as a fallback if that tile is free, and try
   another.

The house type is random among the dwelling types. Running events apply to the
new house.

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
  minimum and maximum length); each starts when the game reaches its year.
  **Open:** confirm the exact year comparison.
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
| `patr` / `raid` | **Open** (bandits) |

**Open:** how a random event picks its region, market or good.

## Bandit encounters

Sometimes, when a merchant moves between regions, the game pauses and the player
chooses to fight, flee or pay a ransom. A result follows: for example the
merchant is captured and returned to headquarters without cargo, or beats the
bandits and takes their money.

**Open:** the chance of an encounter, the odds and the full list of outcomes.
Do not implement until these are established.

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
