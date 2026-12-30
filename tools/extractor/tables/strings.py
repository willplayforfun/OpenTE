"""Extracts the UI / localization string table from ``text.{}``.

``text.{}`` is a standard ``.{}`` container whose directory tree mirrors the
game's dotted string keys: e.g. the leaf reached by ``cons`` -> ``labl`` ->
``dema`` holds the string ``"DEMAND BUILDINGS"`` and is keyed as
``"cons.labl.dema"``.  The game looks strings up by the same dotted key.

Output: a flat ``{ "<dotted.key>": "<string>" }`` map, written by the caller to
``game_data/tables/strings.json`` and loaded by ``DataRegistry`` as the
``strings`` table.

Placeholders
------------
Many strings carry positional placeholder tokens like ``[1 cost]`` /
``[1 building]`` / ``[2 price]`` (e.g. ``cons.labl.conf`` =
``"CONFIRM     ([1 cost] coins)"``).  These are substituted at *runtime* by the
consumer with the appropriate value -- this module emits the templates verbatim.

Encoding
--------
The strings are Windows-1252 (cp1252): notably ``0x80`` is the Euro sign.  We
decode as cp1252 so those bytes round-trip into proper Unicode, then the JSON
writer emits UTF-8.
"""
from __future__ import annotations

from pathlib import Path

from ..containers.container import ChildEntry, DirNode


def _decode_leaf(text_data: bytes, node: DirNode, entry: ChildEntry) -> str:
    if entry.size <= 4:
        # A value this short is held in the entry itself, where a longer one
        # has its offset from the directory.
        value = entry.abs_off - node.offset
        blob = (value & 0xFFFFFFFF).to_bytes(4, "little")[: entry.size]
    else:
        blob = text_data[entry.abs_off : entry.abs_off + entry.size]
    # Strings are NUL-terminated; the leaf may carry trailing slack after it.
    nul = blob.find(b"\x00")
    if nul >= 0:
        blob = blob[:nul]
    return blob.decode("cp1252", "replace")


def extract_ini_strings(path: Path) -> dict[str, str]:
    """Some window text is kept in `Ini/*.ini` files rather than `text.{}`.
    Returns `{"ini.<Section>.<key>": value}` for one of them."""
    strings: dict[str, str] = {}
    section = ""
    for line in path.read_text(encoding="cp1252").splitlines():
        line = line.strip()
        if line.startswith("[") and line.endswith("]"):
            section = line[1:-1]
        elif "=" in line:
            key, value = line.split("=", 1)
            strings[f"ini.{section}.{key}"] = value
    return strings


# The population bonus of four episodes is scored the other way round from what
# their texts say: these make the texts say what is scored. Each is a passage of
# `epis.blur.<ep>.blur` and what replaces it.
_POPULATION_BLURBS: dict[str, tuple[tuple[str, str], ...]] = {
    "ep02": (
        ("WEALTH AND CITY POPULATION", "WEALTH AND REGION POPULATION"),
        ("the most populous city in each of the four homelands adds points for "
         "each of its citizens",
         "the towns of each of the four homelands add points for each of their "
         "citizens"),
        ("Build up the population of the largest town in your region",
         "Build up the population of all the towns in your region"),
    ),
    "ep03": (
        ("WEALTH AND REGION POPULATION", "WEALTH AND CITY POPULATION"),
        ("the total population of all the towns in your homeland",
         "the population of the largest town in your homeland"),
    ),
    "ep09": (
        ("WEALTH AND CITY POPULATION", "WEALTH AND REGION POPULATION"),
        ("Create and support a city in your home region",
         "Create and support towns in your home region"),
        ("the most populous city in each of the three home regions adds points",
         "the towns of each of the three home regions add their population in "
         "points"),
    ),
    "ep14": (
        ("WEALTH & REGIONAL POPULATION", "WEALTH & CITY POPULATION"),
        ("the total population of all the towns in your homeland",
         "the population of the largest town in your homeland"),
    ),
}
# Episodes whose one-line `spec` texts are each other's.
_SWAPPED_SPECS = (("ep02", "ep03"), ("ep09", "ep14"))


def correct_victory_texts(strings: dict[str, str]) -> None:
    """Rewrites the victory conditions that misdescribe the population bonus. A
    text in another wording, as in another language, is left as it is."""
    for first, second in _SWAPPED_SPECS:
        a, b = f"epis.blur.{first}.spec", f"epis.blur.{second}.spec"
        if ("largest town" in strings.get(a, "")
                and "entire population" in strings.get(b, "")):
            strings[a], strings[b] = strings[b], strings[a]
    for episode, passages in _POPULATION_BLURBS.items():
        key = f"epis.blur.{episode}.blur"
        text = strings.get(key)
        if text is None or not all(old in text for old, _new in passages):
            continue
        for old, new in passages:
            text = text.replace(old, new)
        strings[key] = text


def extract_strings(text_data: bytes, text_root: DirNode) -> dict[str, str]:
    """Walks ``text.{}``'s directory tree into a flat dotted-key -> string map.

    ``text_root`` is the tree returned by ``parse_tree(text_data, footer)``.
    Top-level scopes (``cons``, ``adva``, ``tuto``, ...) become the first key
    segment, so a leaf is keyed exactly as the game references it (no ``text.``
    prefix), e.g. ``"cons.labl.titl"``.
    """
    strings: dict[str, str] = {}

    def walk(node: DirNode, prefix: str) -> None:
        for child in node.children:
            if child.kind != "dir" and child.flag == 1:
                # The next directory's header, listed as a last entry; its tag
                # can collide with a real string's (epis.blur.ep21.blur).
                continue
            key = f"{prefix}.{child.tag}" if prefix else child.tag
            if child.kind == "dir" and child.dir is not None:
                walk(child.dir, key)
            else:
                strings[key] = _decode_leaf(text_data, node, child)

    walk(text_root, "")
    return strings
