"""Exports `tables/episodes.json` from `Data/data.{}`'s `epis.<ep>.*`
sub-tables: `comm` (production recipes/obsolescence), `merc` (famous
merchants), `tech` (available advances), `dmnd` (building commodity demand),
`path` (prices of laying pathways), `regi` (regions), `play` (the families),
`even` (historical events), and the calendar, economy, random event and New Game
fields of the episode record itself.

See `spec/data-model.md` ("`tables/episodes.json`").
"""
from __future__ import annotations

from typing import Any, Callable

from ..containers.container import DirNode, find_dir, require_dir, subdirs
from ..containers.record import Field, FieldFlag, parse_record
from .common import flatten, fv, iter_table_records

_PATH_PRICE_COLUMNS = ("none", "road", "trai", "rail", "cana", "wate")


def _extract_inputs(inpu_value: Any) -> list[dict[str, Any]]:
    """Decodes an `inpu` field value into `[{"commodity": id, "amount": qty}, ...]`.

    `inpu` is None (no recipe), a single `(commodity, qty)` pair, or a tuple
    of two such pairs (`((c1, q1), (c2, q2))`).
    """
    if inpu_value is None:
        return []
    if isinstance(inpu_value, tuple) and len(inpu_value) == 2:
        first, second = inpu_value
        if isinstance(first, tuple):
            return [{"commodity": c, "amount": q} for c, q in inpu_value]
        return [{"commodity": first, "amount": second}]
    return []


def _extract_commodities(data: bytes, comm_dir: DirNode) -> dict[str, dict[str, Any]]:
    commodities: dict[str, dict[str, Any]] = {}
    for tag, fields in iter_table_records(data, comm_dir):
        commodities[tag] = {
            "inputs": _extract_inputs(fv(fields, "inpu")),
            # Production time of one unit in ticks, at base price.
            "rate": fv(fields, "rate"),
            "produced_by_building": fv(fields, "prod"),
            "research_required": fv(fields, "tech"),
            "base_price_override": fv(fields, "base"),
            "obsolescence": {
                # The older good this one replaces.
                "replaces": fv(fields, "supe"),
                "inferior_to": fv(fields, "infe"),
                # The good whose arrival removes this one.
                "removed_by": fv(fields, "remo"),
            },
        }
    return commodities


def _extract_merchants(data: bytes, merc_dir: DirNode) -> list[dict[str, Any]]:
    merchants = []
    for _tag, fields in iter_table_records(data, merc_dir):
        merchants.append({
            "name": fv(fields, "name", ""),
            "hire_cost": fv(fields, "cost", 0),
            "ability": fv(fields, "abil"),
        })
    return merchants


def _extract_demand(data: bytes, dmnd_dir: DirNode) -> dict[str, dict[str, dict[str, Any]]]:
    """`dmnd.<building>.<commodity>` is the pair (coins added, interval in ticks
    between additions at base price)."""
    demand: dict[str, dict[str, dict[str, Any]]] = {}
    for btag, bfields in iter_table_records(data, dmnd_dir):
        demand[btag] = {ctag: {"coins": field.value[0], "interval": field.value[1]}
                        for ctag, field in bfields.items()}
    return demand


def _extract_events(data: bytes, even_dir: DirNode) -> list[dict[str, Any]]:
    """`even.<id>`: the historical events of an episode."""
    return [{"id": tag,
             "name": fv(fields, "name", ""),
             "year": fv(fields, "year", 0),
             "type": fv(fields, "type"),
             "target": fv(fields, "targ"),
             "min_length": fv(fields, "mind", 0),
             "max_length": fv(fields, "maxd", 0)}
            for tag, fields in iter_table_records(data, even_dir)]


def _extract_path_prices(data: bytes, path_dir: DirNode) -> dict[str, dict[str, Any]]:
    """`path.<type>`: the price per tile of laying a path of that type, by what
    is already on the tile."""
    return {tag: {column: fv(fields, column, 0) for column in _PATH_PRICE_COLUMNS}
            for tag, fields in iter_table_records(data, path_dir)}


def _extract_regions(data: bytes, regi_dir: DirNode) -> list[dict[str, Any]]:
    regions = []
    for tag, fields in iter_table_records(data, regi_dir):
        regions.append({
            "id": tag,
            "name": fv(fields, "name", ""),
            "file": fv(fields, "file"),
            "music": fv(fields, "musi"),
            "x": fv(fields, "xcoo"),
            "y": fv(fields, "ycoo"),
            # How many buildings of each of the map's site groups stand.
            "quotas": flatten(fv(fields, "grou")),
        })
    return regions


def _references(fields: dict[str, Field], name: str) -> list[Any]:
    """The list of ids a field holds; empty if the record has no such field.

    A record without the field can show the header of the sub-table of the same
    name in its place, which is not a list of ids."""
    field = fields.get(name)
    if field is None or field.flag != FieldFlag.REFERENCE:
        return []
    return flatten(field.value)


def _extract_signs(data: bytes, sign_dir: DirNode) -> dict[str, dict[str, Any]]:
    """`sign.<suid>`: the signpost standing at a map edge. `mate` is the
    signpost it leads to, which lies on another region's map, `dist` how many
    ticks the way there takes, `peri` how likely an encounter on the way is and
    `forc` how strong."""
    return {tag: {"name": fv(fields, "name", ""), "mate": fv(fields, "mate"),
                  "distance": fv(fields, "dist", 0),
                  "peril": fv(fields, "peri", 0), "force": fv(fields, "forc", 0)}
            for tag, fields in iter_table_records(data, sign_dir)
            if fv(fields, "mate") is not None}


def _extract_players(data: bytes, play_dir: DirNode) -> list[dict[str, Any]]:
    """`play.<plaN>`: the families of an episode, in order. `plaN` is the
    player a map's headquarters names in `starting_player`. Starting
    money is `medi`; `easy` and `hard` are unused."""
    return [{"family": fv(fields, "fami", ""),
             "region": fv(fields, "star"),
             "x": fv(fields, "xcoo", 0),
             "y": fv(fields, "ycoo", 0),
             "money": fv(fields, "medi", 0)}
            for _tag, fields in iter_table_records(data, play_dir)]


def _extract_luxury_sales(data: bytes, root: DirNode) -> dict[str, dict[str, Any]]:
    """`game.vict`: the goods whose sale in certain regions scores points.
    Returns, by episode, `{"made_in": region or None, "markets": {region:
    goods}}`: the goods that count in each market region, and for an episode with
    `made_in` the region that a good must have been made in or sold in."""
    node = require_dir(require_dir(root, "game"), "vict")
    fields, _next_off = parse_record(data, node.offset)
    sales: dict[str, dict[str, Any]] = {}
    for episode in ("08", "12"):
        sales[f"ep{episode}"] = {
            "made_in": None,
            "markets": {
                fields[f"er{episode}"].value: flatten(fields[f"wl{episode}"].value),
                fields[f"wr{episode}"].value: flatten(fields[f"el{episode}"].value),
            },
        }
    sales["ep13"] = {"made_in": "zanz",
                     "markets": {"": flatten(fields["ep13"].value)}}
    return sales


def extract_episodes(data: bytes, root: DirNode) -> dict[str, dict[str, Any]]:
    """Returns `{episode_id: {...}, ...}` for every episode in `epis`."""
    luxury_sales = _extract_luxury_sales(data, root)
    episodes: dict[str, dict[str, Any]] = {}
    for ep_dir in subdirs(require_dir(root, "epis")):
        ep = ep_dir.tag
        ep_fields, _next_off = parse_record(data, ep_dir.offset)

        def table(tag: str, extract: Callable[[bytes, DirNode], Any], missing: Any) -> Any:
            table_dir = find_dir(ep_dir, tag)
            return extract(data, table_dir) if table_dir is not None else missing

        technologies = table("tech", iter_table_records, [])
        episodes[ep] = {
            "name": fv(ep_fields, "titl", ""),
            "desc": fv(ep_fields, "desc", ""),
            # Episode Map art (`a_ui/wmap/<map_art>/wmap`) and the Merchant
            # Prince rank value shown on its scores panel.
            "map_art": fv(ep_fields, "wmap"),
            "rank": fv(ep_fields, "rank", 1000),
            # Calendar: first and last year (negative is
            # BC) and ticks per year.
            "start_year": fv(ep_fields, "star", 0),
            "end_year": fv(ep_fields, "endy", 0),
            "ticks_per_year": fv(ep_fields, "tick", 0),
            # Order on the New Game list; absent for the tutorial.
            "list_order": fv(ep_fields, "newg"),
            "no_ai": bool(fv(ep_fields, "noai", 0)),
            # Score multipliers, and the trade ratios before and from tick `late`.
            "victory_weight": fv(ep_fields, "vict", 1.0),
            "wealth_weight": fv(ep_fields, "weal", 1.0),
            "luxury_sales": luxury_sales.get(ep),
            "late_tick": fv(ep_fields, "late", 0),
            "trade_ratio": fv(ep_fields, "itra", 0),
            "late_trade_ratio": fv(ep_fields, "ltra", 0),
            # The population check's thresholds.
            "growth_threshold": fv(ep_fields, "grow", 0),
            "decline_threshold": fv(ep_fields, "decl", 0),
            "historical_events": table("even", _extract_events, []),
            "random_events": _references(ep_fields, "even"),
            # The bandit types the episode has.
            "bandits": _references(ep_fields, "band"),
            "signs": table("sign", _extract_signs, {}),
            "regions": table("regi", _extract_regions, []),
            "commodities": table("comm", _extract_commodities, {}),
            "merchants": table("merc", _extract_merchants, []),
            # The abilities a merchant can gain here, none if it has no list,
            # and the lifetime earnings needed for the second, third and fourth.
            "abilities": flatten(fv(ep_fields, "abil")),
            "ability_thresholds": [fv(ep_fields, name, 30000)
                                   for name in ("abl2", "abl3", "abl4")],
            "technologies": [f"{ep}.{tag}" for tag, _fields in technologies],
            "demand": table("dmnd", _extract_demand, {}),
            # The guards this episode offers, in the game's order.
            "guards": flatten(fv(ep_fields, "guar")),
            "players": table("play", _extract_players, []),
            "path_prices": table("path", _extract_path_prices, {}),
        }

    return episodes
