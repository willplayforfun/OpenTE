"""Exports the transporter sprites of `Data/unit.{}` and `tables/units.json`.

Layout: `<tran>/pla<1-4>/row<r>/walk/dir<0-7>/<frame>`, one `pla` per family
colour. `row0` is the unit itself; other rows are the wagons it pulls. A frame's
tag is its number. Sprite ids are `unit.<tran>.pla<n>.row<r>.dir<d>.<frame>`.

`tables/units.json` holds, per transporter and row, the number of frames of a
walk cycle and, where the data has them, the smoke origin of each of the eight
directions in pixels from the sprite's placement point.
"""
from __future__ import annotations

import struct
from pathlib import Path
from typing import Any, Callable

from ..containers.container import DirNode, find_dir, subdirs
from ..manifest import SpriteEntry
from .export import export_sprite

_SPRITE_FLAG = 0x61366720
_SMOKE_TAG = "spec"
_DIRECTIONS = 8


def _smoke_offset(data: bytes, frames: DirNode) -> list[int] | None:
    """The two int16 stored in the `spec` entry of a direction, if it has one.

    The value sits in the directory entry itself, in place of an offset.
    """
    for index, child in enumerate(frames.children):
        if child.tag == _SMOKE_TAG:
            value_at = frames.offset + 16 + index * 16 + 8
            return list(struct.unpack_from("<hh", data, value_at))
    return None


def extract_unit_sprites(data: bytes, root: DirNode, output_dir: Path,
                         on_item: Callable[[int, int], None] | None = None,
                         ) -> tuple[list[SpriteEntry], dict[str, Any]]:
    """Returns the sprite entries and the contents of `tables/units.json`."""
    entries: list[SpriteEntry] = []
    units: dict[str, Any] = {}
    transporters = subdirs(root)
    for number, transporter in enumerate(transporters, 1):
        rows: dict[str, Any] = {}
        for colour in subdirs(transporter):
            for row in subdirs(colour):
                walk = find_dir(row, "walk")
                if walk is None:
                    continue
                frame_count = 0
                smoke: list[list[int] | None] = [None] * _DIRECTIONS
                for direction in range(_DIRECTIONS):
                    frames = find_dir(walk, f"dir{direction}")
                    if frames is None:
                        continue
                    smoke[direction] = _smoke_offset(data, frames)
                    for leaf in frames.children:
                        if leaf.flag != _SPRITE_FLAG:
                            continue
                        frame = int.from_bytes(leaf.tag.encode("latin1"), "big")
                        sprite_id = (f"unit.{transporter.tag}.{colour.tag}.{row.tag}"
                                     f".dir{direction}.{frame}")
                        relative_path = (Path("sprites") / "units" / transporter.tag / colour.tag
                                         / row.tag / f"dir{direction}_{frame:02d}.png")
                        entry = export_sprite(data, leaf, sprite_id, relative_path, output_dir)
                        if entry is not None:
                            entries.append(entry)
                            frame_count = max(frame_count, frame + 1)
                # The colours share one shape, so any of them describes the row.
                info: dict[str, Any] = {"frames": frame_count}
                if all(offset is not None for offset in smoke):
                    info["smoke"] = smoke
                rows[row.tag] = info
        units[transporter.tag] = rows
        if on_item is not None:
            on_item(number, len(transporters))
    return entries, units
