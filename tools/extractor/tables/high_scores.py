"""Exports `tables/high_scores.json` from `scores.{}`, the High Scores table the
game is installed with: for each episode, entries of a score, a name and the
family (its place in the episode's `play` table).

See `spec/data-model.md` ("`tables/high_scores.json`").
"""
from __future__ import annotations

from pathlib import Path
from typing import Any

from ..containers.container import load, parse_tree
from ..containers.record import parse_record


def extract_high_scores(path: Path) -> dict[str, list[dict[str, Any]]]:
    """Returns `{episode_id: [entry, ...]}`, highest first; empty if there is no
    `scores.{}`."""
    if not path.is_file():
        return {}
    data, footer = load(path)
    root = parse_tree(data, footer)

    table: dict[str, list[dict[str, Any]]] = {}
    for episode in root.children:
        if episode.kind != "dir" or episode.dir is None:
            continue
        entries = []
        for record in episode.dir.children:
            if record.kind != "dir" or record.dir is None:
                continue
            fields, _next_off = parse_record(data, record.dir.offset)
            if "scor" not in fields or "name" not in fields:
                continue  # the next episode's header, listed as a last entry
            entries.append({"score": fields["scor"].value,
                            "name": fields["name"].value,
                            "family": fields["fami"].value if "fami" in fields else 0})
        entries.sort(key=lambda entry: -entry["score"])
        table[episode.tag] = entries
    return table
