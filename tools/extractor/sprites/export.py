"""Writes sprite leaves to `game_data/` as PNGs with their manifest entries."""
from __future__ import annotations

from pathlib import Path
from typing import Callable

from ..containers.container import ChildEntry
from ..manifest import SpriteEntry
from .sprite import decode_sprite, write_png_rgba


def export_sprite(data: bytes, leaf: ChildEntry | None, sprite_id: str, relative_path: Path,
                  output_dir: Path, *, recolour: Callable[[bytes], bytes] | None = None,
                  anchored: bool = True) -> SpriteEntry | None:
    """Decodes `leaf` and writes it to `relative_path` under `output_dir`.

    `recolour` is applied to the RGBA pixels first. With `anchored` False the
    entry leaves the sprite's anchor out, for textures that are not placed at a
    point. Returns None, writing nothing, if there is no leaf or it is not a
    sprite.
    """
    sprite = decode_sprite(data, leaf.abs_off, leaf.size) if leaf is not None else None
    if sprite is None:
        return None
    path = output_dir / relative_path
    path.parent.mkdir(parents=True, exist_ok=True)
    rgba = recolour(sprite.rgba) if recolour else sprite.rgba
    write_png_rgba(path, sprite.width, sprite.height, rgba)
    return SpriteEntry(id=sprite_id, file=relative_path.as_posix(),
                       width=sprite.width, height=sprite.height,
                       anchor_x=sprite.anchor_x if anchored else 0,
                       anchor_y=sprite.anchor_y if anchored else 0)
