"""Exports `tables/anims.json`: the building animation scripts of `anim.{}`.

Each is a short program of three-character instructions, kept as its text.
See `spec/data-model.md` ("`tables/anims.json`").
"""
from __future__ import annotations

from ..containers.container import DirNode, require_dir


def extract_anims(data: bytes, root: DirNode) -> dict[str, str]:
    """Returns `{script_name: script}` for every entry of `anim.{}` `bldg`."""
    scripts: dict[str, str] = {}
    for child in require_dir(root, "bldg").children:
        if child.kind != "leaf" or child.flag == 1:
            continue
        blob = data[child.abs_off : child.abs_off + child.size]
        scripts[child.tag] = blob.split(b"\x00", 1)[0].decode("latin1")
    return scripts
