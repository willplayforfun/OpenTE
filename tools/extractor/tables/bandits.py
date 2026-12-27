"""Exports the `band` table (bandit/raider types) from `Data/data.{}`.

See `spec/data-model.md` ("`tables/bandits.json`").
"""
from __future__ import annotations

from typing import Any

from ..containers.container import DirNode, require_dir
from .common import fv, iter_table_records


def extract_bandits(data: bytes, root: DirNode) -> dict[str, dict[str, Any]]:
    """Returns `{bandit_id: {...}, ...}` for every record in `band`."""
    bandits: dict[str, dict[str, Any]] = {}
    for tag, fields in iter_table_records(data, require_dir(root, "band")):
        bandits[tag] = {
            "name": fv(fields, "name", ""),
            "desc": fv(fields, "desc", ""),
            "atta": fv(fields, "atta", 0),
            "defe": fv(fields, "defe", 0),
            "forc": fv(fields, "forc", 0),
            "rang": fv(fields, "rang", 0),
            "spee": fv(fields, "spee", 0),
            "amphibious": bool(fv(fields, "aqua", 0)),
        }

    return bandits
