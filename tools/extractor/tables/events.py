"""Exports the `even` table (random/scripted event definitions) from
`Data/data.{}`.

Only `name` plus numeric tuning parameters (`scop` = scope,
`maxd`/`mind`/`medd` = max/min/medium duration, `spec`/`luxd`/`food`/`mild`
= effect-magnitude knobs whose exact per-event meaning is unknown) are
present in the source data -- there is no `desc` field. Event
*triggers/effects* are not in the data either (see
[simulation.md](../../spec/simulation.md)), so these raw parameters are passed through under `params` as a
starting point/reference rather than mapped to named fields.
"""
from __future__ import annotations

from typing import Any

from ..containers.container import DirNode, require_dir
from .common import iter_table_records


def extract_events(data: bytes, root: DirNode) -> dict[str, dict[str, Any]]:
    """Returns `{event_id: {"name": ..., "params": {...}}, ...}` for every
    record in `even`."""
    events: dict[str, dict[str, Any]] = {}
    for tag, fields in iter_table_records(data, require_dir(root, "even")):
        params = {name: field.value for name, field in fields.items() if name != "name"}
        events[tag] = {
            "name": fields.get("name").value if "name" in fields else "",
            "params": params,
        }

    return events
