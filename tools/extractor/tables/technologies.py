"""Exports `tables/technologies.json`, joining `tech.<ep>.<id>` (flavor text)
with `epis.<ep>.tech.<id>` (gameplay fields) from `Data/data.{}`.

See `spec/data-model.md` ("`tables/technologies.json`").

`excl` (`0` or `600`, purpose unknown) is passed through
opaquely as `extra.excl` rather than mapped to a named field.
"""
from __future__ import annotations

from typing import Any

from ..containers.container import DirNode, find_dir, require_dir, subdirs
from .common import fv, iter_table_records


def _as_list(value: Any) -> list[Any]:
    if value is None:
        return []
    if isinstance(value, tuple):
        return list(value)
    return [value]


def extract_technologies(data: bytes, root: DirNode) -> dict[str, dict[str, Any]]:
    """Returns `{"<ep>.<id>": {...}, ...}` for every per-episode advance."""
    # episode -> {id -> flavor text}, from `tech.<ep>.<id>.long`
    descriptions: dict[str, dict[str, str]] = {}
    for ep_dir in subdirs(require_dir(root, "tech")):
        descriptions[ep_dir.tag] = {}
        for tag, fields in iter_table_records(data, ep_dir):
            long_text = fv(fields, "long")
            if long_text is not None:
                descriptions[ep_dir.tag][tag] = long_text

    technologies: dict[str, dict[str, Any]] = {}
    for ep_dir in subdirs(require_dir(root, "epis")):
        ep = ep_dir.tag
        tech_dir = find_dir(ep_dir, "tech")
        if tech_dir is None:
            continue
        for tag, fields in iter_table_records(data, tech_dir):
            technologies[f"{ep}.{tag}"] = {
                "name": "",
                "flavor_text": descriptions.get(ep, {}).get(tag, ""),
                "episode": ep,
                "cost": fv(fields, "pric", 0),
                "available_at_tick": fv(fields, "dela", 0),
                "unlocks": {
                    "buildings": _as_list(fv(fields, "bldg")),
                    "transporters": _as_list(fv(fields, "unit")),
                    "pathways": _as_list(fv(fields, "path")),
                },
                "extra": {"excl": fv(fields, "excl")},
            }

    return technologies
