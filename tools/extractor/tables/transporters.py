"""Exports the `tran` table (transporter definitions) from `Data/data.{}`,
joined with each episode's `epis.<ep>.tran` per-episode stats.

See `spec/data-model.md` ("`tables/transporters.json`").
"""
from __future__ import annotations

from typing import Any

from ..containers.container import DirNode, find_dir, require_dir, subdirs
from .common import fv, iter_table_records

_SPEED_NETWORKS = ("none", "road", "trai", "rail", "cana", "deep", "dese")


def extract_transporters(data: bytes, root: DirNode) -> dict[str, dict[str, Any]]:
    """Returns `{transporter_id: {...}, ...}` for every record in `tran`,
    with a `by_episode` map populated from `epis.<ep>.tran`."""
    transporters: dict[str, dict[str, Any]] = {}
    for tag, fields in iter_table_records(data, require_dir(root, "tran")):
        transporters[tag] = {
            "name": fv(fields, "name", ""),
            "depot_class": fv(fields, "depo"),
            "is_boat": bool(fv(fields, "boat", 0)),
            "anim": bool(fv(fields, "anim", 0)),
            # The sprite row of each wagon pulled, and the gap before it.
            "wagons": [{"row": row, "spacing": spacing} for row, spacing
                       in zip(fv(fields, "foll", ()), fv(fields, "fosp", ()))],
            "by_episode": {},
        }

    for ep_dir in subdirs(require_dir(root, "epis")):
        tran_dir = find_dir(ep_dir, "tran")
        if tran_dir is None:
            continue
        for tag, fields in iter_table_records(data, tran_dir):
            if tag not in transporters:
                continue
            transporters[tag]["by_episode"][ep_dir.tag] = {
                "capacity": fv(fields, "capa", 0),
                "cost": fv(fields, "cost", 0),
                "path_type": fv(fields, "path", "none"),
                "tech": fv(fields, "tech"),
                # The kind of depot a market needs for it; "none" needs none.
                "site": fv(fields, "site", "none"),
                "speed": {net: fv(fields, net, 0) for net in _SPEED_NETWORKS},
            }

    return transporters
