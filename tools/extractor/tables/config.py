"""Exports `tables/config.json`, the economy constants of `Data/data.{}`'s
`game` table, under descriptive names.

See `spec/data-model.md` ("`tables/config.json`").
"""
from __future__ import annotations

from typing import Any

from ..containers.container import DirNode, require_dir
from ..containers.record import parse_record

# Output name -> (sub-table of `game`, or None for `game` itself; field name).
_CONSTANTS: dict[str, tuple[str | None, str]] = {
    "price_step_away_from_base": (None, "psca"),
    "price_step_toward_base": (None, "psct"),
    "price_fall_away_from_base": (None, "psfa"),
    "price_fall_toward_base": (None, "psft"),
    "resource_profit_margin": (None, "rfuz"),
    "surplus_weight": (None, "sasf"),
    "surplus_weight_max": (None, "sasm"),
    "house_centre_pull": (None, "dens"),
    "event_chance": (None, "evmn"),
    "event_chance_step": (None, "evin"),
    "event_chance_max": (None, "evmx"),
    "merchant_impatience_ticks": (None, "mimp"),
    "no_route_reminder_ticks": (None, "mnor"),
    "pause_tip_tick": (None, "rpau"),
    "victory_tip_tick": (None, "rvic"),
    "transporter_depreciation": (None, "tdep"),
    "parley_factor": (None, "parl"),
    "bandit_loot_kept": (None, "squa"),
    "bandit_force_value": (None, "forc"),
    "bandit_recovery_ticks": ("uber", "sign"),
    "population_interval": ("uber", "mark"),
    "price_history": ("tune", "prhp"),
    "demand_reset_ticks": ("tune", "ddro"),
}


def extract_config(data: bytes, root: DirNode) -> dict[str, Any]:
    """Returns `{name: value}` for every economy constant."""
    game = require_dir(root, "game")
    records = {table: parse_record(data, (require_dir(game, table) if table else game).offset)[0]
               for table in {table for table, _field in _CONSTANTS.values()}}
    config = {name: records[table][field].value
              for name, (table, field) in _CONSTANTS.items()}
    # `game.dlev.<N>`: the least demand rate, in coins a tick, shown as level N.
    levels, _next_off = parse_record(data, require_dir(game, "dlev").offset)
    config["demand_levels"] = [field.value for field in levels.values()]
    return config
