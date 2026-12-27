"""Exports the `bldg` table (building definitions) from `Data/data.{}`.

`bldg` is organized as one sub-table per culture/era set (`chi1`, `chi2`,
`eur1`-`eur5`, `ind1`-`ind3`, `mon1`/`mon2`, `per1`-`per3`, `tbaz`), each
containing per-building records with `cost`/`look`/`name`/`desc`. Shared
category/type/flag fields (`cate`/`type`/`mili`/`reli`) live in the `defa`
("default") set, keyed by the same building id.

See `spec/data-model.md` for the schema.
"""
from __future__ import annotations

from typing import Any

from ..containers.container import DirNode, find_dir, require_dir
from ..containers.record import parse_record
from ..sprites.buildings import find_flag_offsets
from .common import fv, iter_table_records

# Culture/era sets that hold actual building definitions (excludes `defa`,
# `cher`, `flag`, `regi`, which are shared/sprite-only sets).
CULTURE_SETS = (
    "chi1", "chi2",
    "eur1", "eur2", "eur3", "eur4", "eur5",
    "ind1", "ind2", "ind3",
    "mon1", "mon2",
    "per1", "per2", "per3",
    "tbaz",
)


def _get_footprint(bldg_data: bytes, bldg_root: DirNode,
                   culture: str, building_id: str, look: str | None) -> dict[str, int]:
    """Read `futx`/`futy` from `bldg.{}` → <culture>/<id>/rot0/terr (or regi).

    Lookup order:
    1. <culture>/<id>/rot0/terr  — culture-specific path (e.g. eur1/mark)
    2. cher/<look>/rot0/terr     — shared-sprite redirect when look is set
    3. <alt_culture>/<id>/rot0/terr — any other culture that has the same
       building id; handles cases like mon1/mon2 markets which have cher=0
       but no market entries in bldg.{}/mon1/. Footprints are the same in every
       culture that has the building.
    """
    def _read_futx_futy(culture_key: str, bldg_key: str) -> dict[str, int] | None:
        for layer in ("terr", "regi"):
            layer_dir = find_dir(bldg_root, culture_key, bldg_key, "rot0", layer)
            if layer_dir is None:
                continue
            fields, _ = parse_record(bldg_data, layer_dir.offset)
            fx = fields.get("futx")
            fy = fields.get("futy")
            if fx is not None and fy is not None:
                return {"width": fx.value, "height": fy.value}
        return None

    result = _read_futx_futy(culture, building_id)
    if result:
        return result

    if look:
        result = _read_futx_futy("cher", look)
        if result:
            return result

    # Fallback: try any other culture that has this building id. Covers
    # mon1/mon2 markets (and similar gaps) where the primary culture has no
    # market entries in bldg.{} and cher=0/look=None, so the two paths above
    # both fail. All cultures store the same futx/futy for a given building
    # type, so borrowing from another culture is correct.
    for alt_culture in CULTURE_SETS:
        if alt_culture == culture:
            continue
        result = _read_futx_futy(alt_culture, building_id)
        if result:
            return result

    return {"width": 1, "height": 1}


def extract_buildings(data: bytes, root: DirNode,
                      bldg_data: bytes | None = None,
                      bldg_root: DirNode | None = None) -> dict[str, dict[str, Any]]:
    """Returns `{"<culture>.<id>": {...}, ...}` for every building record.

    Field provenance:
      - `name`/`desc`/`cost`/`look` come from the culture-set record itself
        (falling back to `defa` for `name`/`desc` if the culture record
        doesn't override them).
      - `category`/`type`/`military`/`religion` come from the `defa` record
        for the same building id.
      - `footprint` (`futx`/`futy`) comes from `bldg.{}` (the sprite
        container), not from `data.{}`. Pass `bldg_data`/`bldg_root` to get
        real dimensions; without them every building defaults to 1×1.
    """
    table = require_dir(root, "bldg")
    defa_records = dict(iter_table_records(data, require_dir(table, "defa")))

    buildings: dict[str, dict[str, Any]] = {}
    for culture in CULTURE_SETS:
        culture_dir = find_dir(table, culture)
        if culture_dir is None:
            continue
        for tag, fields in iter_table_records(data, culture_dir):
            base_fields = defa_records.get(tag, {})
            look = fv(fields, "look")

            if bldg_data is not None and bldg_root is not None:
                footprint = _get_footprint(bldg_data, bldg_root, culture, tag, look)
            else:
                footprint = {"width": 1, "height": 1}

            building_type = fv(base_fields, "type")
            flags: list[list[int]] = []
            if bldg_root is not None:
                flags = find_flag_offsets(bldg_root, culture, tag, building_type,
                                          look, bool(fv(fields, "cher", 0)))

            buildings[f"{culture}.{tag}"] = {
                "name": fv(fields, "name") or fv(base_fields, "name") or "",
                "desc": fv(fields, "desc") or fv(base_fields, "desc") or "",
                "culture_set": culture,
                "build_cost": fv(fields, "cost", 0),
                "footprint": footprint,
                "category": fv(base_fields, "cate"),
                # Region Map tile and map-key colour (defa redd/gree/blue).
                "color": [fv(base_fields, c, 0) for c in ("redd", "gree", "blue")],
                "type": building_type,
                "flags": flags,
                # How many units of each good it demands a market's money
                # for that good can build up to (0 if it demands nothing).
                "demand_units": fv(base_fields, "dema", 0),
                "military": bool(fv(base_fields, "mili", 0)),
                "religion": bool(fv(base_fields, "reli", 0)),
                "look": look,
                "shared_look": bool(fv(fields, "cher", 0)),
                "aqua": bool(fv(base_fields, "aqua", 0)),
                "dirt": fv(base_fields, "dirt"),
                # The animation script it names, if it names one.
                "anim": fv(fields, "anim") or fv(base_fields, "anim"),
                "sprites": {"default": f"bldg.{culture}.{tag}"},
            }

    return buildings


def extract_map_colors(data: bytes, root: DirNode) -> dict[str, list[int]]:
    """`game.colo` RGB triples. `unse` paints the buildings hidden in the
    Region Map's map keys; `pla1`..`pla4` are the player colours."""
    return {tag: [fv(fields, c, 0) for c in ("redd", "gree", "blue")]
            for tag, fields in iter_table_records(data, require_dir(root, "game", "colo"))}
