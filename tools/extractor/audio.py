"""Extracts audio: sound effects (`Data/soun.{}`), interface sounds
(`Data/axvi.{}`), music (`Data/musi.{}`) and the market ambience scripts
(`soun.btrk`).

A clip is a directory entry whose flag is the clip's type: `loaf` (raw PCM
behind a 20-byte header) or `mp3 `. See `spec/audio.md`.
"""
from __future__ import annotations

import struct
import wave
from pathlib import Path
from typing import Any, Iterator

from .containers.container import ChildEntry, DirNode, load, parse_tree, require_dir, subdirs
from .containers.record import parse_record
from .manifest import AudioEntry
from .tables.common import fv
from .tables.json_io import write_json

_LOAF = int.from_bytes(b"loaf", "big")
_MP3 = int.from_bytes(b"mp3 ", "big")
_LOAF_HEADER = struct.Struct("<4s4I")  # magic, channels, rate, bits, samples


def _clips(node: DirNode, prefix: str) -> Iterator[tuple[str, ChildEntry]]:
    for child in node.children:
        if child.flag in (_LOAF, _MP3):
            yield f"{prefix}.{child.tag}", child
        elif child.kind == "dir":
            yield from _clips(child.dir, f"{prefix}.{child.tag}")


def _write_wav(path: Path, data: bytes, clip: ChildEntry) -> None:
    magic, channels, rate, bits, samples = _LOAF_HEADER.unpack_from(data, clip.abs_off)
    frames_size = samples * channels * bits // 8
    if magic != b"LOAF" or clip.size != _LOAF_HEADER.size + frames_size:
        raise ValueError(f"{path.name}: not a LOAF clip")
    start = clip.abs_off + _LOAF_HEADER.size
    with wave.open(str(path), "wb") as out:
        out.setnchannels(channels)
        out.setsampwidth(bits // 8)
        out.setframerate(rate)
        out.writeframes(data[start:start + frames_size])


def _extract_container(path: Path, prefix: str, output_dir: Path) -> list[AudioEntry]:
    data, footer = load(path)
    entries = []
    for clip_id, clip in _clips(parse_tree(data, footer), prefix):
        music = clip.flag == _MP3
        relative = Path("audio") / f"{clip_id}.{'mp3' if music else 'wav'}"
        if music:
            (output_dir / relative).write_bytes(data[clip.abs_off:clip.abs_off + clip.size])
        else:
            _write_wav(output_dir / relative, data, clip)
        entries.append(AudioEntry(id=clip_id, file=relative.as_posix(),
                                  kind="music" if music else "sound"))
    return entries


def extract_audio(data_dir: Path, output_dir: Path) -> list[AudioEntry]:
    """Writes every clip to `audio/<id>.wav|mp3`. Ids are the clip's path in
    its container: `soun.inte.text`, `axvi.bdwn`, `musi.menu`."""
    (output_dir / "audio").mkdir(parents=True, exist_ok=True)
    entries = []
    for name, prefix in (("soun.{}", "soun"), ("axvi.{}", "axvi"), ("musi.{}", "musi")):
        entries += _extract_container(data_dir / name, prefix, output_dir)
    return entries


def extract_ambient_tracks(data_dir: Path, output_dir: Path) -> dict[str, list[dict[str, Any]]]:
    """`soun.btrk.<biz1..biz5>`: the timed sound scripts of market ambience,
    written to `tables/ambient_tracks.json`."""
    data, footer = load(data_dir / "soun.{}")
    tracks = {}
    for track in subdirs(require_dir(parse_tree(data, footer), "btrk")):
        steps: dict[int, dict[str, Any]] = {}
        for record in subdirs(track):
            fields, _next_off = parse_record(data, record.offset)
            if fv(fields, "soun") is None:
                continue
            steps[int.from_bytes(record.tag.encode("latin1"), "big")] = {
                "sound": fv(fields, "soun"),
                "variants": fv(fields, "maxr"),
                "volume": fv(fields, "volu"),
                "volume_range": fv(fields, "vran"),
                "pan": fv(fields, "pann"),
                "pan_range": fv(fields, "pran"),
                "time": fv(fields, "time"),
            }
        tracks[track.tag] = [steps[i] for i in sorted(steps)]
    write_json(output_dir / "tables" / "ambient_tracks.json", tracks)
    return tracks
