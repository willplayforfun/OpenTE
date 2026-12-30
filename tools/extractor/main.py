#!/usr/bin/env python3
"""Extractor CLI.

Reads data and sprites from a user's own copy of Trade Empires and writes
OpenTE's `game_data/` directory (JSON tables + PNG sprites + maps +
manifest), per `spec/data-model.md`.

Usage::

    python -m extractor.main                       # opens the window
    python -m extractor.main --game-dir PATH [--output PATH]   # command line
    python -m extractor.main --cli                 # command line, prompts for the path
    python -m extractor.main --gui [--game-dir PATH] [--output PATH]  # window, prefilled

Run with no arguments, the extractor opens a small window for choosing the
game directory and the output directory and shows progress. If the window
can't be opened (no display, or Tk is not installed) it falls back to
prompting on the command line. If `--output` is omitted, output is written
to `./game_data` -- run this next to (or pass `--output` pointing at) the
OpenTE game executable so it can find its data automatically (see
`core::find_game_data_dir` in `game/src/core/paths.cpp`).
"""
from __future__ import annotations

import argparse
import sys
from pathlib import Path
from typing import Any, Callable

from .audio import extract_ambient_tracks, extract_audio
from .containers.container import DirNode, load, parse_tree
from .game_directory import GameDirectory, find_game_directory
from .manifest import Manifest, MapEntry, TableEntry, write_manifest
from .maps.region import extract_map
from .sprites.buildings import extract_building_sprites
from .sprites.decorations import extract_decoration_sprites
from .sprites.font import extract_fonts
from .sprites.terrain import (extract_bridge_sprites, extract_marker_sprites,
                              extract_terrain_textures_all_cultures)
from .sprites.ui import extract_ui_sprites, extract_main_menu_sprites
from .sprites.units import extract_unit_sprites
from .tables.abilities import extract_abilities
from .tables.anims import extract_anims
from .tables.bandits import extract_bandits
from .tables.buildings import extract_buildings, extract_map_colors
from .tables.commodities import extract_commodities
from .tables.config import extract_config
from .tables.episodes import extract_episodes
from .tables.events import extract_events
from .tables.guards import extract_guards
from .tables.high_scores import extract_high_scores
from .tables.json_io import write_json
from .tables.strings import correct_victory_texts, extract_ini_strings, extract_strings
from .tables.technologies import extract_technologies
from .tables.transporters import extract_transporters

# Called as `progress(step, total, label, fraction)`: when an extraction
# stage begins (`step` counts from 1, `fraction` 0.0), again as the stage
# works through its items (`fraction` is how much of the stage is done), and
# once more as `progress(total, total, "Done", 1.0)` when everything has been
# written.
ProgressCallback = Callable[[int, int, str, float], None]

# Number of stages `run()` reports; keep in sync with the `steps.begin(...)`
# calls in `run()`.
STEP_COUNT = 14


class ExtractionCancelled(BaseException):
    """Raised from a progress callback or the log stream to stop `run()`.

    Derives from BaseException so the `except Exception` blocks inside the
    extraction can't swallow it.
    """


class _Steps:
    def __init__(self, callback: ProgressCallback | None) -> None:
        self._callback = callback
        self._index = 0
        self._label = ""

    def begin(self, label: str) -> None:
        self._index += 1
        self._label = label
        if self._callback is not None:
            self._callback(self._index, STEP_COUNT, label, 0.0)

    def item(self, done: int, total: int) -> None:
        """Reports `done` of `total` items of the current step as finished."""
        if self._callback is not None and total > 0:
            self._callback(self._index, STEP_COUNT, self._label, done / total)

    def finish(self) -> None:
        if self._callback is not None:
            self._callback(STEP_COUNT, STEP_COUNT, "Done", 1.0)


# Each entry: (table id, extractor function). The extractor receives
# `data.{}`'s bytes + parsed root and returns a JSON-serializable object.
_TABLE_EXTRACTORS: list[tuple[str, Callable[[bytes, DirNode], Any]]] = [
    ("commodities", extract_commodities),
    ("buildings", extract_buildings),
    ("transporters", extract_transporters),
    ("bandits", extract_bandits),
    ("guards", extract_guards),
    ("abilities", extract_abilities),
    ("technologies", extract_technologies),
    ("episodes", extract_episodes),
    ("events", extract_events),
    ("map_colors", extract_map_colors),
    ("config", extract_config),
]


def _prompt_for_game_directory() -> GameDirectory:
    while True:
        raw = input("Path to your Trade Empires installation directory: ").strip().strip('"')
        if not raw:
            continue
        game_dir = find_game_directory(Path(raw))
        if game_dir is not None:
            return game_dir
        print(f"  '{raw}' doesn't look like a Trade Empires installation "
              "(expected to find 'Trade Empires.exe' and 'Data\\data.{}').")


def _resolve_game_directory(arg: str | None) -> GameDirectory:
    if arg is not None:
        game_dir = find_game_directory(Path(arg))
        if game_dir is None:
            print(f"error: '{arg}' doesn't look like a Trade Empires installation "
                  "(expected to find 'Trade Empires.exe' and 'Data\\data.{}').",
                  file=sys.stderr)
            sys.exit(1)
        return game_dir
    return _prompt_for_game_directory()


def _extract_tables(data: bytes, root: DirNode, output_dir: Path,
                    bldg_data: bytes | None = None,
                    bldg_root: DirNode | None = None) -> tuple[list[TableEntry], dict[str, Any]]:
    tables_dir = output_dir / "tables"
    tables_dir.mkdir(parents=True, exist_ok=True)

    entries = []
    results: dict[str, Any] = {}
    for table_id, extractor in _TABLE_EXTRACTORS:
        if table_id == "buildings" and bldg_data is not None and bldg_root is not None:
            table = extractor(data, root, bldg_data, bldg_root)
        else:
            table = extractor(data, root)
        results[table_id] = table
        relative_path = Path("tables") / f"{table_id}.json"
        write_json(output_dir / relative_path, table)
        entries.append(TableEntry(id=table_id, file=str(relative_path).replace("\\", "/")))
    return entries, results


def _discover_maps(
    episodes: dict[str, dict[str, Any]],
    maps_dir: Path,
) -> list[tuple[str, str, str, dict[str, Any]]]:
    """Discovers extractable maps from the episodes table and Maps/ directory.

    Iterates every episode's regions in order, looks for a corresponding
    `<file_stem>.{}` file, and returns one entry per found file:
      (map_id, episode_id, file_stem, episode_region_dict)

    `map_id` is `<ep_id>_<region_id>` (e.g. `ep01_chin`, `ep02_meso`).
    `episode_region_dict` is the matching entry from `episodes[ep]["regions"]`
    (used to supply the region's canonical id/name to `extract_map`).

    Sorted deterministically by episode then region order; skips any region
    whose map file does not exist on disk.
    """
    result: list[tuple[str, str, str, dict[str, Any]]] = []
    for ep_id, ep_data in sorted(episodes.items()):
        for region in ep_data.get("regions", []):
            file_stem = region.get("file", "")
            region_id = region.get("id", "")
            if not file_stem or not region_id:
                continue
            map_file = maps_dir / f"{file_stem}.{{}}"
            if not map_file.is_file():
                continue
            map_id = f"{ep_id}_{region_id}"
            result.append((map_id, ep_id, file_stem, region))
    return result


def _extract_maps(
    game_dir: GameDirectory,
    data_data: bytes,
    data_root: DirNode,
    episodes: dict[str, dict[str, Any]],
    output_dir: Path,
    on_item: Callable[[int, int], None] | None = None,
) -> list[MapEntry]:
    maps_dir = output_dir / "maps"
    maps_dir.mkdir(parents=True, exist_ok=True)

    discovered = _discover_maps(episodes, game_dir.maps_dir)
    if not discovered:
        print("  warning: no map files found in Maps/ directory")

    map_entries = []

    for i, (map_id, episode, file_stem, ep_region) in enumerate(discovered, 1):
        map_data, map_footer = load(game_dir.maps_dir / f"{file_stem}.{{}}")
        map_root = parse_tree(map_data, map_footer)

        # Pass only the single matching region so extract_map picks the right
        # id/name for episode_regions[0] without being confused by sibling regions.
        result = extract_map(map_data, map_root, map_id=map_id, episode=episode,
                              episode_regions=[ep_region], data_data=data_data, data_root=data_root)

        relative_path = Path("maps") / f"{map_id}.json"
        write_json(output_dir / relative_path, result)
        map_entries.append(MapEntry(id=map_id, file=str(relative_path).replace("\\", "/")))
        if on_item is not None:
            on_item(i, len(discovered))

    return map_entries


def run(game_dir: GameDirectory, output_dir: Path,
        progress: ProgressCallback | None = None) -> None:
    steps = _Steps(progress)
    output_dir.mkdir(parents=True, exist_ok=True)

    print(f"Extracting from: {game_dir.path}")
    print(f"Writing output to: {output_dir}")

    steps.begin("Reading game data tables")
    data_data, data_footer = load(game_dir.data_dir / "data.{}")
    data_root = parse_tree(data_data, data_footer)

    # Load bldg.{} before tables so extract_buildings can read futx/futy footprints.
    bldg_data, bldg_footer = load(game_dir.data_dir / "bldg.{}")
    bldg_root = parse_tree(bldg_data, bldg_footer)

    table_entries, tables = _extract_tables(data_data, data_root, output_dir,
                                             bldg_data=bldg_data, bldg_root=bldg_root)
    for entry in table_entries:
        print(f"  wrote table '{entry.id}' -> {entry.file}")

    steps.begin("Extracting maps")
    print("Discovering and extracting maps...")

    map_entries = _extract_maps(game_dir, data_data, data_root, tables["episodes"], output_dir,
                              steps.item)
    print(f"  {len(map_entries)} maps extracted")
    for entry in map_entries:
        print(f"    {entry.id} -> {entry.file}")

    steps.begin("Extracting building sprites")
    print("Extracting building sprites...")
    sprite_entries = extract_building_sprites(bldg_data, bldg_root, tables["buildings"], output_dir)
    print(f"  {len(sprite_entries)} building sprites written")

    steps.begin("Extracting terrain textures")
    print("Extracting terrain textures (all cultures)...")
    m_ui_data, m_ui_footer = load(game_dir.data_dir / "m_ui,u.{}")
    m_ui_root = parse_tree(m_ui_data, m_ui_footer)
    terrain_entries = extract_terrain_textures_all_cultures(m_ui_data, m_ui_root, output_dir)
    sprite_entries += terrain_entries
    table_entries.append(TableEntry(id="terrain_textures", file="tables/terrain_textures.json"))
    print(f"  {len(terrain_entries)} terrain sprites written")

    steps.begin("Extracting bridge and marker sprites")
    print("Extracting bridge sprites...")
    bridge_entries = extract_bridge_sprites(m_ui_data, m_ui_root, output_dir)
    sprite_entries += bridge_entries
    table_entries.append(TableEntry(id="bridges", file="tables/bridges.json"))
    print(f"  {len(bridge_entries)} bridge sprites written")

    sprite_entries += extract_marker_sprites(m_ui_data, m_ui_root, output_dir)

    steps.begin("Extracting transporter sprites")
    print("Extracting transporter sprites (this takes a while)...")
    unit_data, unit_footer = load(game_dir.data_dir / "unit.{}")
    unit_entries, units = extract_unit_sprites(unit_data, parse_tree(unit_data, unit_footer),
                                               output_dir, steps.item)
    sprite_entries += unit_entries
    write_json(output_dir / "tables" / "units.json", units)
    table_entries.append(TableEntry(id="units", file="tables/units.json"))
    print(f"  {len(unit_entries)} transporter sprites written")

    steps.begin("Extracting decoration sprites")
    print("Extracting decoration sprites...")
    flor_data, flor_footer = load(game_dir.data_dir / "flor.{}")
    flor_root = parse_tree(flor_data, flor_footer)
    flor_entries = extract_decoration_sprites(flor_data, flor_root, output_dir)
    sprite_entries += flor_entries
    print(f"  {len(flor_entries)} decoration sprites written")

    # a_ui,6.{}: main game UI sprites in RGB565 (181 leaves across 26 dialog groups).
    # a_ui,5.{} holds the same dialog-group art in RGB555 PLUS the exclusive
    # 'main/' group (main-menu background, button highlights, logos).
    steps.begin("Extracting interface sprites")
    print("Extracting a_ui sprites (this takes a while)...")
    a_ui_data, a_ui_footer = load(game_dir.data_dir / "a_ui,6.{}")
    a_ui_root = parse_tree(a_ui_data, a_ui_footer)
    a_ui_entries = extract_ui_sprites("a_ui", a_ui_data, a_ui_root, output_dir, steps.item)
    sprite_entries += a_ui_entries

    steps.begin("Extracting main menu sprites")
    print("Extracting main menu sprites (a_ui,5.{}/main/)...")
    a_ui5_data, a_ui5_footer = load(game_dir.data_dir / "a_ui,5.{}")
    a_ui5_root = parse_tree(a_ui5_data, a_ui5_footer)
    main_entries = extract_main_menu_sprites(a_ui5_data, a_ui5_root, output_dir, steps.item)
    sprite_entries += main_entries

    # d_ui,5.{}: the icons of goods, transporters, guards, abilities, messages and
    # the like, in ARGB4444 with per-pixel alpha (379 leaves).
    # d_ui,6.{} is byte-identical to d_ui,5 -- skipped.
    steps.begin("Extracting icons")
    print("Extracting d_ui sprites (this takes a while)...")
    d_ui_data, d_ui_footer = load(game_dir.data_dir / "d_ui,5.{}")
    d_ui_root = parse_tree(d_ui_data, d_ui_footer)
    d_ui_entries = extract_ui_sprites("d_ui", d_ui_data, d_ui_root, output_dir, steps.item)
    sprite_entries += d_ui_entries

    # font.{}: glyph atlases and metrics for all four faces.
    steps.begin("Extracting fonts")
    print("Extracting fonts...")
    font_data, font_footer = load(game_dir.data_dir / "font.{}")
    font_root = parse_tree(font_data, font_footer)
    font_stems = extract_fonts(font_data, font_root, output_dir)
    print(f"  {len(font_stems)} font face/size pairs written")

    # text.{}: UI / localization string table (dotted-key -> string), e.g.
    # "cons.labl.titl" -> "C O N S T R U C T I O N". Loaded as the `strings`
    # table; UI code looks strings up by key.
    steps.begin("Extracting UI strings")
    print("Extracting UI strings...")
    text_data, text_footer = load(game_dir.data_dir / "text.{}")
    text_root = parse_tree(text_data, text_footer)
    strings = extract_strings(text_data, text_root)
    strings.update(extract_ini_strings(game_dir.path / "Ini" / "DetailDialog[].ini"))
    correct_victory_texts(strings)
    write_json(output_dir / "tables" / "strings.json", strings)
    table_entries.append(TableEntry(id="strings", file="tables/strings.json"))
    print(f"  {len(strings)} strings written")

    high_scores = extract_high_scores(game_dir.path / "scores.{}")
    write_json(output_dir / "tables" / "high_scores.json", high_scores)
    table_entries.append(TableEntry(id="high_scores", file="tables/high_scores.json"))

    anim_data, anim_footer = load(game_dir.data_dir / "anim.{}")
    anims = extract_anims(anim_data, parse_tree(anim_data, anim_footer))
    write_json(output_dir / "tables" / "anims.json", anims)
    table_entries.append(TableEntry(id="anims", file="tables/anims.json"))

    steps.begin("Extracting audio")
    print("Extracting audio...")
    audio_entries = extract_audio(game_dir.data_dir, output_dir)
    extract_ambient_tracks(game_dir.data_dir, output_dir)
    table_entries.append(TableEntry(id="ambient_tracks", file="tables/ambient_tracks.json"))
    print(f"  {len(audio_entries)} clips written")

    steps.begin("Writing manifest")
    print("Writing manifest...")
    manifest = Manifest(sprites=sprite_entries, tables=table_entries, maps=map_entries,
                        audio=audio_entries)
    manifest_path = write_manifest(output_dir, manifest)
    print(f"  {manifest_path.name} ({len(sprite_entries)} sprites, {len(table_entries)} tables, {len(map_entries)} maps)")

    print("Done.")
    steps.finish()


def _run_cli(game_dir_arg: str | None, output: str) -> int:
    game_dir = _resolve_game_directory(game_dir_arg)
    try:
        run(game_dir, Path(output))
    except (ValueError, OSError) as e:
        print(f"error: {e}", file=sys.stderr)
        return 1
    return 0


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--game-dir", help="Path to your Trade Empires installation directory")
    parser.add_argument("--output", default=None,
                         help="Output directory for extracted data (default: ./game_data)")
    parser.add_argument("--gui", action="store_true",
                         help="Open the window, prefilled with --game-dir/--output")
    parser.add_argument("--cli", action="store_true",
                         help="Never open the window; prompt on the command line if needed")
    args = parser.parse_args(argv)

    # Plain double-click / no arguments opens the window; any explicit path
    # keeps the scriptable command-line behaviour.
    want_gui = args.gui or (not args.cli and args.game_dir is None and args.output is None)
    if want_gui:
        from . import gui
        try:
            return gui.run_gui(args.game_dir, args.output)
        except gui.GuiUnavailable as e:
            print(f"Can't open the window ({e}); continuing on the command line.",
                  file=sys.stderr)

    return _run_cli(args.game_dir, args.output or "game_data")


if __name__ == "__main__":
    sys.exit(main())
