"""Exports the building, flag and signpost sprites of `bldg.{}`.

A building's set is `cher` when its `data.{}` record has the `cher` flag, else
its culture set; the directory is the record's `look`, else the building id.
Under it, `rot0/terr/pla0` (or `regi`) holds the image. A directory may also
hold a *directory* named `pla0` (sprite metadata), so the image leaf is picked by
kind. Buildings with several frames (farms, mines) keep them as numbered
leaves inside that directory; frame 0 is used.
"""
from __future__ import annotations

import struct
from pathlib import Path
from typing import Any

from ..containers.container import ChildEntry, DirNode, find_child, find_dir
from ..manifest import SpriteEntry
from .export import export_sprite

_ROTATIONS = ("rot0", "rot1", "rot2", "rot3")
_LAYERS = ("terr", "regi")


def _frames(directory: DirNode) -> list[ChildEntry]:
    """The image leaves of a frame directory, tagged 0, 1, 2... in order."""
    by_number = {int.from_bytes(c.tag.encode("latin1"), "big"): c
                 for c in directory.children
                 if c.kind == "leaf" and c.tag.startswith("\x00") and c.size > 16}
    frames = []
    while len(frames) in by_number:
        frames.append(by_number[len(frames)])
    return frames


def _find_building_frames(bldg_root: DirNode, culture: str, building_id: str,
                          look: str | None, shared_look: bool,
                          rotations: tuple[str, ...] = _ROTATIONS) -> list[ChildEntry]:
    """Every frame of a building's placed sprite; empty if it has just one image."""
    building_dir = find_dir(bldg_root, "cher" if shared_look else culture, look or building_id)
    if building_dir is None:
        return []
    for rot in rotations:
        for layer in _LAYERS:
            layer_dir = find_dir(building_dir, rot, layer)
            if layer_dir is None:
                continue
            for entry in layer_dir.children:
                if entry.tag == "pla0" and entry.dir is not None:
                    return _frames(entry.dir)
    return []


def _find_pla0(building_dir: DirNode,
               rotations: tuple[str, ...] = _ROTATIONS) -> ChildEntry | None:
    for rot in rotations:
        for layer in _LAYERS:
            layer_dir = find_dir(building_dir, rot, layer)
            if layer_dir is None:
                continue
            # A repeated tag means its first entry: where a frame directory
            # comes before a single image, the image is its frame 0.
            for c in layer_dir.children:
                if c.tag != "pla0":
                    continue
                if c.kind == "leaf" and c.size > 16:
                    return c
                if c.dir is None:
                    continue
                for frame in c.dir.children:
                    if frame.tag == "\x00\x00\x00\x00" and frame.kind == "leaf":
                        return frame
    return None


_SIGNPOST_IDS = ("sptr", "spro", "spra", "spca", "spde")
_SIGNPOST_ROTATIONS = (1, 3, 5, 7)


def _find_signpost_sprite(bldg_root: DirNode, signpost_id: str, rotation: int) -> ChildEntry | None:
    """Returns `cher/<id>/rot<rotation>/terr/pla0`. Signposts
    are shared by all cultures and use only the odd rotations."""
    node = find_dir(bldg_root, "cher", signpost_id, f"rot{rotation}", "terr")
    entry = find_child(node, "pla0") if node is not None else None
    return entry if entry is not None and entry.kind == "leaf" else None


_FLAG_COLOURS = 5  # `pla0` is unowned (white), `pla1`..`pla4` the families
_FLAG_FRAMES = 12  # frame 0 hangs still, the rest are the wave


def _find_flag_frame(bldg_root: DirNode, colour: int, frame: int) -> ChildEntry | None:
    """Returns `flag/rot0/terr/pla<colour>/<frame>`, or None."""
    node = find_dir(bldg_root, "flag", "rot0", "terr", f"pla{colour}")
    if node is None:
        return None
    # Frames are leaves tagged with their number.
    tag = frame.to_bytes(4, "big").decode("latin1")
    for child in node.children:
        if child.tag == tag and child.kind == "leaf" and child.size > 16:
            return child
    return None


_OFFSET_FLAG = 0x5A  # an (int16, int16) pair held in the entry itself


def find_flag_offsets(bldg_root: DirNode, culture: str, building_id: str, building_type: str,
                      look: str | None, shared_look: bool) -> list[list[int]]:
    """Where ownership flags stand on a building, in screen pixels from the
    building's own anchor point.

    Headquarters-type buildings (`bdep`) have one flag per `off0`..`off3`
    entry. Workshops (`bpro`) have one at `spec`, taken from the
    `terr/pla0` directory when there is one, and at (0, 0) without a `spec`.
    Nothing else flies a flag.
    """
    if building_type not in ("bdep", "bpro"):
        return []
    node = find_dir(bldg_root, "cher" if shared_look else culture, look or building_id,
                    "rot0", "terr")
    if node is None:
        return []

    def offset(directory: DirNode, tag: str) -> list[int] | None:
        for child in directory.children:  # the first of a repeated tag wins
            if child.tag == tag and child.flag == _OFFSET_FLAG:
                value = child.abs_off - directory.offset  # the entry's inline value
                return list(struct.unpack("<hh", struct.pack("<i", value)))
        return None

    if building_type == "bdep":
        return [o for i in range(4) if (o := offset(node, f"off{i}")) is not None]
    for child in node.children:
        if child.tag == "pla0" and child.dir is not None:
            node = child.dir
            break
    return [offset(node, "spec") or [0, 0]]


def _find_building_sprite(bldg_root: DirNode, culture: str, building_id: str,
                          look: str | None, shared_look: bool,
                          rotations: tuple[str, ...] = _ROTATIONS) -> ChildEntry | None:
    """Returns the leaf of the building's placed sprite, or None."""
    building_dir = find_dir(bldg_root, "cher" if shared_look else culture, look or building_id)
    if building_dir is None:
        return None
    return _find_pla0(building_dir, rotations)


def extract_building_sprites(bldg_data: bytes, bldg_root: DirNode,
                             buildings: dict[str, dict[str, Any]],
                             output_dir: Path) -> list[SpriteEntry]:
    """Exports every building in every culture set (`buildings` is the exported
    table), the ownership flags and the signposts. The ids are
    `bldg.<culture>.<building>` (with `.rot<n>` added for each further way it
    can face, and `.f<n>` for the further animation frames of resource
    buildings), `bldg.flag.pla<colour>.<frame>` and
    `bldg.cher.<signpost>.rot<rotation>`."""
    entries: list[SpriteEntry] = []

    def export(leaf: ChildEntry | None, sprite_id: str) -> bool:
        entry = export_sprite(bldg_data, leaf, sprite_id,
                              Path("sprites") / f"{sprite_id}.png", output_dir)
        if entry is not None:
            entries.append(entry)
        return entry is not None

    for key, building in sorted(buildings.items()):
        culture, building_id = key.split(".", 1)
        source = (bldg_root, culture, building_id, building.get("look"),
                  building.get("shared_look", False))
        export(_find_building_sprite(*source), f"bldg.{key}")
        if building.get("type") != "sipo":  # signposts are exported below
            for rotation in _ROTATIONS[1:]:
                export(_find_building_sprite(*source, (rotation,)), f"bldg.{key}.{rotation}")
        if building.get("type") == "bres":
            for suffix, rotations in [("", _ROTATIONS)] + [(f".{r}", (r,)) for r in _ROTATIONS[1:]]:
                frames = _find_building_frames(*source, rotations)
                for number, leaf in enumerate(frames[1:], start=1):
                    export(leaf, f"bldg.{key}{suffix}.f{number}")
    for colour in range(_FLAG_COLOURS):
        for frame in range(_FLAG_FRAMES):
            if not export(_find_flag_frame(bldg_root, colour, frame),
                          f"bldg.flag.pla{colour}.{frame}"):
                print(f"  warning: no flag sprite pla{colour} frame {frame}")
    for signpost_id in _SIGNPOST_IDS:
        for rotation in _SIGNPOST_ROTATIONS:
            if not export(_find_signpost_sprite(bldg_root, signpost_id, rotation),
                          f"bldg.cher.{signpost_id}.rot{rotation}"):
                print(f"  warning: no signpost sprite {signpost_id} rot{rotation}")
    return entries
