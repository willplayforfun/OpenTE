"""Exports the `abil` table (special-merchant abilities) from `Data/data.{}`.

`abil` is a flat array of 13 records indexed 0-12 by a raw int32 (not a
4-letter id).
`epis.<ep>.merc.<i>.abil` indexes into this array.

See `spec/data-model.md` ("`tables/abilities.json`").
"""
from __future__ import annotations

from typing import Any

from ..containers.container import DirNode, require_dir
from ..containers.record import iter_records
from .common import fv

_NUM_ABILITIES = 13


def extract_abilities(data: bytes, root: DirNode) -> list[dict[str, Any]]:
    """Returns a 13-element list (index 0-12) of ability dicts."""
    abil_dir = require_dir(root, "abil")

    table_off = min(child.abs_off for child in abil_dir.children)

    abilities: list[dict[str, Any]] = []
    for idx, (_tag, _off, fields) in enumerate(iter_records(data, table_off, len(abil_dir.children))):
        if idx >= _NUM_ABILITIES:
            break  # the 14th "record" is the table's own directory spillover
        abilities.append({
            "id": idx,
            "name": fv(fields, "name", ""),
            "desc": fv(fields, "desc", ""),
            "bonus": fv(fields, "bonu", 0),
            "rank": fv(fields, "rank", 0),
        })

    return abilities
