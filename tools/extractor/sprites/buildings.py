"""Resolves a building's placed sprite in `bldg.{}`.

The EXE's rule (placement code, 0x4ac9f5): the set is `cher` when the
building's `data.{}` record has the `cher` flag, else its culture set; the
directory is the record's `look`, else the building id. Under it,
`rot0/terr/pla0` (or `regi`) holds the image. A directory may also hold a
*directory* named `pla0` (sprite metadata), so the image leaf is picked by
kind. Buildings with several frames (farms, mines) keep them as numbered
leaves inside that directory; frame 0 is used.
"""
from __future__ import annotations

from ..containers.container import ChildEntry, DirNode, find_child

_ROTATIONS = ("rot0", "rot1", "rot2", "rot3")
_LAYERS = ("terr", "regi")


def _find_pla0(building_dir: DirNode) -> list | None:
    for rot in _ROTATIONS:
        rot_entry = find_child(building_dir, rot)
        if rot_entry is None or rot_entry.dir is None:
            continue
        for layer in _LAYERS:
            layer_entry = find_child(rot_entry.dir, layer)
            if layer_entry is None or layer_entry.dir is None:
                continue
            entries = [c for c in layer_entry.dir.children if c.tag == "pla0"]
            for c in entries:
                if c.kind == "leaf" and c.size > 16:
                    return [rot, layer, "pla0"], c
            for c in entries:
                if c.dir is None:
                    continue
                for frame in c.dir.children:
                    if frame.tag == "\x00\x00\x00\x00" and frame.kind == "leaf":
                        return [rot, layer, "pla0", "0"], frame
    return None


SIGNPOST_IDS = ("sptr", "spro", "spra", "spca", "spde")
SIGNPOST_ROTATIONS = (1, 3, 5, 7)


def find_signpost_sprite(bldg_root: DirNode, signpost_id: str, rotation: int) -> ChildEntry | None:
    """Returns `cher/<id>/rot<rotation>/terr/pla0` (0x51dc00). Signposts
    are shared by all cultures and use only the odd rotations."""
    entry = None
    node = bldg_root
    for tag in ("cher", signpost_id, f"rot{rotation}", "terr", "pla0"):
        if node is None:
            return None
        entry = find_child(node, tag)
        if entry is None:
            return None
        node = entry.dir
    return entry if entry is not None and entry.kind == "leaf" else None


def find_building_sprite(bldg_root: DirNode, culture: str, building_id: str,
                          look: str | None, shared_look: bool) -> ChildEntry | None:
    """Returns the leaf of the building's placed sprite, or None."""
    set_entry = find_child(bldg_root, "cher" if shared_look else culture)
    if set_entry is None or set_entry.dir is None:
        return None
    building_entry = find_child(set_entry.dir, look or building_id)
    if building_entry is None or building_entry.dir is None:
        return None
    found = _find_pla0(building_entry.dir)
    return found[1] if found else None
