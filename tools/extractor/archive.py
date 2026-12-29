"""Backing up an extracted `game_data/` folder to a zip file, and restoring it.

An archive holds the folder's contents, with `manifest.json` at its root.
"""
from __future__ import annotations

import json
import os
import shutil
import uuid
import zipfile
from pathlib import Path, PurePosixPath
from typing import Callable

from .manifest import DATA_DIR_NAME, MANIFEST_NAME

# Called as `progress(done, total)` in files. It may raise to stop the work,
# which then leaves nothing behind.
Progress = Callable[[int, int], None]


class ArchiveError(Exception):
    """The archive can't be used; the message says why."""


def _parse_manifest(raw: bytes) -> tuple[int, list[str]] | None:
    """Returns (format version, table and map files) from a manifest's bytes,
    or None if it isn't a manifest of extracted data."""
    try:
        manifest = json.loads(raw.decode("utf-8"))
        version = manifest["format_version"]
        files = [entry["file"] for key in ("tables", "maps") for entry in manifest[key]]
    except (ValueError, KeyError, TypeError):
        return None
    if type(version) is not int or not files or not all(isinstance(f, str) for f in files):
        return None
    return version, files


def data_version(data_dir: Path) -> int | None:
    """The format version of the extracted data in `data_dir`, or None if the
    folder doesn't hold a complete extraction.

    Only the tables and maps are checked for, not the thousands of sprites, so
    that this is cheap enough to run while the user types.
    """
    try:
        parsed = _parse_manifest((data_dir / MANIFEST_NAME).read_bytes())
        if parsed is None:
            return None
        version, files = parsed
        return version if all((data_dir / f).is_file() for f in files) else None
    except OSError:
        return None


def export_archive(data_dir: Path, archive: Path, progress: Progress | None = None) -> int:
    """Writes everything in `data_dir` to `archive` and returns the file count.

    An existing archive of that name is only replaced once the new one is
    complete.
    """
    data_dir = data_dir.resolve()
    archive = archive.resolve()
    if archive.is_relative_to(data_dir):
        raise ArchiveError("Save the archive outside the folder being exported.")
    files = sorted(path for path in data_dir.rglob("*") if path.is_file())
    partial = archive.with_name(f"{archive.name}.{uuid.uuid4().hex[:8]}.partial")
    try:
        with zipfile.ZipFile(partial, "w") as zf:
            for i, path in enumerate(files, 1):
                # PNGs are compressed already.
                method = zipfile.ZIP_STORED if path.suffix == ".png" else zipfile.ZIP_DEFLATED
                zf.write(path, path.relative_to(data_dir).as_posix(), compress_type=method)
                if progress is not None:
                    progress(i, len(files))
        os.replace(partial, archive)
    finally:
        partial.unlink(missing_ok=True)
    return len(files)


def _members(zf: zipfile.ZipFile) -> tuple[int, list[tuple[zipfile.ZipInfo, PurePosixPath]]]:
    """Checks an open archive and returns its format version and its files with
    their paths relative to the data folder."""
    names = set(zf.namelist())
    # Also accept a zip made by compressing the folder itself.
    for prefix in ("", f"{DATA_DIR_NAME}/"):
        if prefix + MANIFEST_NAME in names:
            break
    else:
        raise ArchiveError(f"This isn't an archive of extracted data (no {MANIFEST_NAME}).")

    parsed = _parse_manifest(zf.read(prefix + MANIFEST_NAME))
    if parsed is None:
        raise ArchiveError(f"The archive's {MANIFEST_NAME} can't be read.")
    version, required = parsed
    missing = [f for f in required if prefix + f not in names]
    if missing:
        raise ArchiveError(f"The archive is incomplete: {missing[0]} is missing.")

    members = []
    for info in zf.infolist():
        if info.is_dir() or not info.filename.startswith(prefix):
            continue
        relative = PurePosixPath(info.filename[len(prefix):])
        if relative.is_absolute() or any(part == ".." or ":" in part or "\\" in part
                                         for part in relative.parts):
            raise ArchiveError(f"The archive holds an unsafe path: {info.filename}")
        members.append((info, relative))
    return version, members


def archive_version(archive: Path) -> int:
    """The format version of the data in `archive`; raises if it isn't usable."""
    try:
        with zipfile.ZipFile(archive) as zf:
            return _members(zf)[0]
    except zipfile.BadZipFile as e:
        raise ArchiveError("That file isn't a zip archive.") from e


def import_archive(archive: Path, data_dir: Path, progress: Progress | None = None) -> int:
    """Replaces the contents of `data_dir` with those of `archive` and returns
    the file count.

    The archive is unpacked beside `data_dir` first and swapped in at the end,
    so a failed or cancelled import leaves the existing data as it was.
    """
    data_dir = data_dir.resolve()
    if archive.resolve().is_relative_to(data_dir):
        raise ArchiveError("The archive is inside the folder it would replace. Move it first.")
    tag = uuid.uuid4().hex[:8]
    staging = data_dir.with_name(f"{data_dir.name}.importing-{tag}")
    retired = data_dir.with_name(f"{data_dir.name}.replaced-{tag}")
    try:
        with zipfile.ZipFile(archive) as zf:
            _, members = _members(zf)
            staging.mkdir(parents=True)
            for i, (info, relative) in enumerate(members, 1):
                target = staging.joinpath(*relative.parts)
                target.parent.mkdir(parents=True, exist_ok=True)
                with zf.open(info) as source, open(target, "wb") as out:
                    shutil.copyfileobj(source, out)
                if progress is not None:
                    progress(i, len(members))

        had_data = data_dir.exists()
        if had_data:
            data_dir.rename(retired)
        try:
            staging.rename(data_dir)
        except OSError:
            if had_data:
                retired.rename(data_dir)
            raise
    except zipfile.BadZipFile as e:
        raise ArchiveError(f"The archive is damaged: {e}") from e
    finally:
        shutil.rmtree(staging, ignore_errors=True)
    shutil.rmtree(retired, ignore_errors=True)
    return len(members)
