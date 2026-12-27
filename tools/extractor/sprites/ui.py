"""Extracts all UI sprite leaves from `a_ui,6.{}` and `d_ui,5.{}`, plus the
main-menu `main/` group from `a_ui,5.{}`.

`a_ui,6.{}` (57 MB, RGB565) holds the main game UI: 181 `bg6a` leaves
organised under 26 dialog-group top-level children (`adva`, `comm`, `cons`,
`curs`, `depo`, ...).  `a_ui,5.{}` contains the same dialog-group sprites in
RGB555, plus an additional `main/` group (main-menu background, button
highlights, logos) that is exclusive to `a_ui,5.{}` and not present in
`a_ui,6.{}`.

`d_ui,5.{}` (1.1 MB, ARGB4444) holds debug/dev UI sprites with per-pixel
alpha: 379 leaves including ability icons at `d_ui/abil/<name>` and several
other panel groups.  `d_ui,6.{}` is byte-identical -- we skip it.

All containers use the universal `bg6a` sprite format, already handled by
`sprites.sprite.decode_sprite`. This module recursively walks every directory
in each container, attempts to decode each leaf as a `bg6a` sprite, and
writes the decoded RGBA8888 pixels as a PNG.

Output layout (relative to `game_data/`)::

    sprites/ui/a_ui/<group>/.../<leaf>.png
    sprites/ui/d_ui/<group>/.../<leaf>.png
    sprites/ui/main/<leaf>.png              ← main-menu group from a_ui,5.{}

Sprite IDs follow the dotted container-path convention::

    ui.a_ui.<group>...<leaf>
    ui.d_ui.<group>...<leaf>
    ui.main.<leaf>
"""
from __future__ import annotations

import re
from pathlib import Path
from typing import Callable

from ..containers.container import ChildEntry, DirNode
from ..manifest import SpriteEntry
from .export import export_sprite

# Characters that cannot appear safely in cross-platform filenames.
_UNSAFE_CHARS = re.compile(r"[^\w\-]")


def _safe_tag(tag: str) -> str:
    """Returns `tag` with filesystem-unsafe characters replaced by underscores."""
    return _UNSAFE_CHARS.sub("_", tag) or "_"


def _collect_leaves(node: DirNode, path_parts: list[str]) -> list[tuple[list[str], ChildEntry]]:
    """Recursively collects every leaf entry under `node`.

    Returns a list of (path_parts, leaf) pairs where path_parts is the full
    tag path from the container root down to and including the leaf's own tag.
    """
    result: list[tuple[list[str], ChildEntry]] = []
    for child in node.children:
        child_path = path_parts + [child.tag]
        if child.kind == "leaf":
            result.append((child_path, child))
        elif child.kind == "dir" and child.dir is not None:
            result.extend(_collect_leaves(child.dir, child_path))
    return result


def _export_leaf(data: bytes, leaf: ChildEntry, group: str, path_parts: list[str],
                 output_dir: Path) -> SpriteEntry | None:
    """Exports a leaf under `sprites/ui/<group>/`, keeping its tag path."""
    safe_parts = [_safe_tag(p) for p in path_parts]
    relative_path = Path("sprites", "ui", group, *safe_parts[:-1], safe_parts[-1] + ".png")
    return export_sprite(data, leaf, ".".join(["ui", group, *path_parts]), relative_path,
                         output_dir)


def extract_ui_sprites(
    container_name: str,
    data: bytes,
    root: DirNode,
    output_dir: Path,
    on_item: Callable[[int, int], None] | None = None,
) -> list[SpriteEntry]:
    """Extracts all `bg6a` sprite leaves from a UI container.

    `on_item(done, total)`, if given, is called after each leaf is handled.

    `container_name` is the second component of each sprite ID and the first
    subdirectory level under ``sprites/ui/`` (e.g. ``"a_ui"`` or ``"d_ui"``).

    Every leaf in the tree is attempted; leaves that do not decode as a `bg6a`
    sprite (wrong magic, inconsistent size) are silently skipped.

    Returns a list of `SpriteEntry` records for the manifest.
    """
    leaves = _collect_leaves(root, [])
    entries: list[SpriteEntry] = []
    skipped = 0

    total = len(leaves)
    for i, (path_parts, leaf) in enumerate(leaves, 1):
        sprite_label = ".".join(path_parts)
        print(f"  [{i}/{total}] {container_name}: {sprite_label:<60}", end="\r", flush=True)
        entry = _export_leaf(data, leaf, container_name, path_parts, output_dir)
        if entry is None:
            skipped += 1
        else:
            entries.append(entry)
        if on_item is not None:
            on_item(i, total)

    print(f"  {container_name}: {len(entries)} sprites written" +
          (f" ({skipped} skipped)" if skipped else "") + " " * 40)

    return entries


def extract_main_menu_sprites(
    data: bytes,
    root: DirNode,
    output_dir: Path,
    on_item: Callable[[int, int], None] | None = None,
) -> list[SpriteEntry]:
    """Extracts the `main/` group from `a_ui,5.{}` (main-menu sprites).

    Outputs to ``sprites/ui/main/`` with sprite IDs like ``ui.main.<tag>``.
    The `main/` group is exclusive to `a_ui,5.{}` and contains: lbak (full-
    screen background), stup/stdn (button highlight sprites), dark/drkr
    (overlay tints), brik (brick texture), eido/frog/mile (logos), line
    (divider), and the tiny `comb` entry (skipped if < 32 bytes).
    """
    main_node: DirNode | None = None
    for child in root.children:
        if child.tag == "main" and child.kind == "dir" and child.dir is not None:
            main_node = child.dir
            break
    if main_node is None:
        print("  warning: 'main' group not found in a_ui,5.{}")
        return []

    leaves = _collect_leaves(main_node, [])
    entries: list[SpriteEntry] = []
    skipped = 0

    for i, (path_parts, leaf) in enumerate(leaves, 1):
        entry = _export_leaf(data, leaf, "main", path_parts, output_dir)
        if entry is None:
            skipped += 1
        else:
            entries.append(entry)
        if on_item is not None:
            on_item(i, len(leaves))

    print(f"  main menu: {len(entries)} sprites written" +
          (f" ({skipped} skipped)" if skipped else ""))
    return entries
