"""A small window for running the extractor.

The user picks their Trade Empires directory (checked as they type or
browse) and, optionally, a different output directory, then presses
Extract. A progress bar, the current step and the extractor's log output
show how far along it is.

When the output folder already holds extracted data, its format version is
shown with buttons to back it up to a zip archive or to replace it from one.

The window is light or dark to match the desktop.

The extraction, export and import run on a worker thread; it talks to the
window only through a queue that the window polls, because Tk widgets must be
touched from the main thread alone.
"""
from __future__ import annotations

import base64
import contextlib
import json
import os
import queue
import re
import struct
import sys
import threading
import traceback
from dataclasses import dataclass
from pathlib import Path
from typing import Callable

from .archive import (ArchiveError, archive_version, data_version, export_archive,
                      import_archive)
from .game_directory import GameDirectory, find_game_directory
from .main import STEP_COUNT, ExtractionCancelled, run
from .manifest import DATA_DIR_NAME, FORMAT_VERSION, MANIFEST_NAME
from .theme import apply_theme
from .widgets import IconButton


class GuiUnavailable(Exception):
    """Tk is not installed, or no display could be opened."""


_TITLE = "OpenTE Extractor"
_POLL_MS = 50

# File names of the game executable; the game looks for its data folder next to
# its executable or one level above the folder holding it.
_GAME_BINARIES = ("opente", "opente.exe")

_ICON_NAME = "OpenTE.ico"
_PNG_SIGNATURE = b"\x89PNG\r\n\x1a\n"


# --- The window's icon ---


def _icon_path() -> Path | None:
    """Finds OpenTE.ico: bundled with the packaged executable, else at the repo root."""
    base = Path(getattr(sys, "_MEIPASS", Path(__file__).resolve().parents[2]))
    path = base / _ICON_NAME
    return path if path.is_file() else None


def _icon_png(ico: bytes) -> bytes | None:
    """Returns the largest PNG-encoded image inside an .ico file, if any."""
    _reserved, kind, count = struct.unpack_from("<HHH", ico, 0)
    if kind != 1:
        return None
    best, best_size = None, -1
    for i in range(count):
        width, _h, _c, _r, _planes, _bpp, size, offset = struct.unpack_from(
            "<BBBBHHII", ico, 6 + 16 * i)
        image = ico[offset:offset + size]
        if image.startswith(_PNG_SIGNATURE) and (width or 256) > best_size:
            best, best_size = image, width or 256
    return best


def _set_window_icon(root, tk) -> None:
    """Gives the window the OpenTE icon; a missing or unreadable icon is not an error."""
    path = _icon_path()
    if path is None:
        return
    try:
        if sys.platform == "win32":
            root.iconbitmap(default=str(path))
            return
        png = _icon_png(path.read_bytes())
        if png is not None:
            image = tk.PhotoImage(data=base64.b64encode(png))
            root.iconphoto(True, image)
            root._icon_image = image  # keep a reference so Tk doesn't drop it
    except (tk.TclError, OSError, struct.error):
        pass


# --- Remembering the folders ---


def _settings_path() -> Path:
    """Per-user file remembering the folders chosen in the last run."""
    if sys.platform == "win32":
        base = Path(os.environ.get("APPDATA") or Path.home() / "AppData" / "Roaming")
    elif sys.platform == "darwin":
        base = Path.home() / "Library" / "Application Support"
    else:
        base = Path(os.environ.get("XDG_CONFIG_HOME") or Path.home() / ".config")
    return base / "OpenTE" / "extractor.json"


def _load_settings() -> dict[str, str]:
    try:
        data = json.loads(_settings_path().read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return {}
    if not isinstance(data, dict):
        return {}
    return {key: value for key, value in data.items()
            if key in ("game_dir", "output_dir") and isinstance(value, str)}


def _save_settings(game_dir: str, output_dir: str) -> None:
    """Remembers the folders for next time; failing to write is not an error."""
    path = _settings_path()
    try:
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(json.dumps({"game_dir": game_dir, "output_dir": output_dir}, indent=2),
                        encoding="utf-8")
    except OSError:
        pass


# --- Checking the folders ---


def _clean(text: str) -> Path:
    """The path typed into a field, which may be quoted or start with `~`."""
    return Path(text.strip().strip('"')).expanduser()


def _game_directory(text: str) -> GameDirectory | None:
    """The Trade Empires installation that `text` is or contains, if any."""
    if not text.strip():
        return None
    path = _clean(text)
    return find_game_directory(path) if path.is_dir() else None


def _has_game_binary(directory: Path) -> bool:
    return any((directory / name).is_file() for name in _GAME_BINARIES)


def _beside_game(output: Path) -> bool:
    """True if the game would find `output` as its data folder.

    That holds when the game executable sits next to the folder, or in a
    subfolder of the folder's parent (e.g. `bin/` beside `game_data/`).
    """
    parent = output.parent
    if _has_game_binary(parent):
        return True
    try:
        return any(child.is_dir() and _has_game_binary(child) for child in parent.iterdir())
    except OSError:
        return False


def _check_output_dir(text: str) -> tuple[str | None, str | None, str | None]:
    """Returns (error, warning, note); each is a message or None.

    An error stops extraction from starting. A warning doesn't, but means the
    game probably won't find the result. A note is just information.
    """
    if not text.strip():
        return "Choose an output folder.", None, None
    path = _clean(text).resolve()
    if path.exists() and not path.is_dir():
        return "That path is a file, not a folder.", None, None
    if path.name != DATA_DIR_NAME:
        error = f'The output folder must be named "{DATA_DIR_NAME}" so OpenTE can find it.'
        return error, None, None
    warning = None
    if not _beside_game(path):
        warning = (f"{DATA_DIR_NAME} will not be placed properly relative to an OpenTE "
                   "installation.")
    note = None if path.exists() else "Folder will be created."
    return None, warning, note


# --- Work on the worker thread ---


@dataclass(frozen=True)
class _Task:
    """Something the window does on its worker thread."""

    name: str
    status: str  # shown until the first progress report
    # Whether stopping it part way leaves a half-written output folder. If not,
    # it has to clean up after itself and must not be killed by closing the window.
    leaves_partial_output: bool


_EXTRACTION = _Task("Extraction", "Starting...", leaves_partial_output=True)
_EXPORT = _Task("Export", "Exporting...", leaves_partial_output=False)
_IMPORT = _Task("Import", "Importing...", leaves_partial_output=False)


class _Reporter:
    """The worker thread's line to the window: puts events in its queue, and
    stops the work when the user has cancelled it.

    The events are tuples whose first item names the window's handler.
    """

    def __init__(self, events: "queue.Queue[tuple]", cancelled: threading.Event) -> None:
        self._events = events
        self._cancelled = cancelled
        self._percent = -1

    def check_cancelled(self) -> None:
        if self._cancelled.is_set():
            raise ExtractionCancelled()

    def put(self, *event) -> None:
        self._events.put(event)

    def step(self, step: int, total: int, label: str, fraction: float) -> None:
        """Progress of the extraction, for `run()`."""
        self.check_cancelled()
        self.put("step", step, total, label, fraction)

    def files(self, done: int, total: int) -> None:
        """Progress of an export or import."""
        self.check_cancelled()
        percent = done * 100 // total
        if percent != self._percent:  # tens of thousands of files; don't flood the queue
            self._percent = percent
            self.put("percent", percent)


class _LogWriter:
    """File-like object that sends what is printed to the window.

    A complete line becomes a ("log", text) event. Text ended by a carriage
    return is an in-place status update (the extractor prints these for its
    long loops), so it becomes a ("detail", text) event instead of filling
    the log with hundreds of overwritten lines.
    """

    def __init__(self, reporter: _Reporter) -> None:
        self._reporter = reporter
        self._line = ""

    def write(self, text: str) -> int:
        self._reporter.check_cancelled()
        for token in re.split(r"(\r|\n)", text):
            if token == "\n":
                self._reporter.put("log", self._line)
                self._line = ""
            elif token == "\r":
                if self._line.strip():
                    self._reporter.put("detail", self._line.strip())
                self._line = ""
            else:
                self._line += token
        return len(text)

    def flush(self) -> None:
        # Text without a line ending yet stays buffered until it is finished.
        pass

    def finish(self) -> None:
        if self._line.strip():
            self._reporter.put("log", self._line)
        self._line = ""


def _extract(game: GameDirectory, output_dir: Path, reporter: _Reporter) -> str:
    """Runs the extractor with its output sent to the log."""
    writer = _LogWriter(reporter)
    try:
        with contextlib.redirect_stdout(writer), contextlib.redirect_stderr(writer):
            run(game, output_dir, progress=reporter.step)
    finally:
        writer.finish()
    return f"Data written to {output_dir}"


def _run_worker(work: Callable[[_Reporter], str], reporter: _Reporter) -> None:
    """Does the work and reports how it ended. `work` returns what to say of it."""
    try:
        reporter.put("finished", work(reporter))
    except ExtractionCancelled:
        reporter.put("cancelled")
    except ArchiveError as e:
        reporter.put("log", str(e))
        reporter.put("failed", str(e))
    except Exception as e:  # report anything, so the window never just hangs
        for line in traceback.format_exc().rstrip().split("\n"):
            reporter.put("log", line)
        reporter.put("failed", f"{type(e).__name__}: {e}")


# --- The window ---


def _import_tk():
    try:
        import tkinter as tk
        from tkinter import filedialog, messagebox, ttk
    except ImportError as e:  # Tk is an optional part of some Python installs
        raise GuiUnavailable("tkinter is not installed") from e
    return tk, filedialog, messagebox, ttk


class _ExtractorWindow:
    """The window: its widgets, what the two folders hold and the task running."""

    def __init__(self, game_dir: str | None, output: str | None) -> None:
        self._tk, self._filedialog, self._messagebox, self._ttk = _import_tk()
        try:
            self._root = self._tk.Tk()
        except self._tk.TclError as e:
            raise GuiUnavailable(str(e)) from e
        self._root.title(_TITLE)
        _set_window_icon(self._root, self._tk)
        self._root.minsize(560, 420)
        self._palette = apply_theme(self._root, self._ttk)

        self._game: GameDirectory | None = None
        self._output_ok = False
        self._data_version: int | None = None
        # The state of the manifest `_data_version` was read from, so that typing
        # elsewhere doesn't read it again.
        self._data_key: tuple | None = None

        self._task: _Task | None = None  # while one is running
        self._finished = False  # the last task ran to its end
        self._cancelled = threading.Event()  # of the running task
        self._events: "queue.Queue[tuple]" = queue.Queue()
        self._step = ""  # the extraction step under way

        # Folders given on the command line win over the ones remembered from last time.
        saved = _load_settings()
        self._game_var = self._tk.StringVar(value=game_dir or saved.get("game_dir", ""))
        self._output_var = self._tk.StringVar(
            value=output or saved.get("output_dir") or str(Path(DATA_DIR_NAME).resolve()))

        self._build()
        self._game_var.trace_add("write", lambda *_: self._revalidate())
        self._output_var.trace_add("write", lambda *_: self._revalidate())
        self._root.protocol("WM_DELETE_WINDOW", self._close)
        self._revalidate()

    def show(self) -> None:
        """Blocks until the window is closed."""
        self._poll()
        self._root.mainloop()

    # --- Layout ---

    def _build(self) -> None:
        # Side of the square export/import buttons, scaled with the display.
        icon_size = round(24 * max(1.0, self._root.winfo_fpixels("1i") / 96))
        frame = self._ttk.Frame(self._root, padding=12)
        frame.pack(fill="both", expand=True)
        frame.columnconfigure(1, weight=1)
        frame.rowconfigure(10, weight=1)
        # Kept tall enough for the existing-data line even when it is hidden.
        frame.rowconfigure(3, minsize=icon_size + 4)

        self._build_folders(frame)
        self._build_data_line(frame, icon_size)
        # The dark theme's separator is a bright bevel, so draw a plain line there.
        separator = (self._tk.Frame(frame, height=1, background=self._palette.border)
                     if self._palette.dark else self._ttk.Separator(frame, orient="horizontal"))
        separator.grid(row=6, column=0, columnspan=3, sticky="ew", pady=(0, 8))
        self._build_buttons(frame)
        self._build_progress(frame)

    def _build_folders(self, frame) -> None:
        """Rows 0 to 2, and the messages about the output folder in 4 and 5."""
        self._game_inputs = self._folder_row(
            frame, 0, "Trade Empires folder", self._game_var, "Select your Trade Empires folder")
        self._game_status = self._ttk.Label(frame)
        self._game_status.grid(row=1, column=1, columnspan=2, sticky="w", padx=6, pady=(0, 8))
        self._output_inputs = self._folder_row(
            frame, 2, "Output folder", self._output_var, "Select the output folder")
        # Two fixed rows (rather than showing/hiding labels) so the layout
        # doesn't jump as messages come and go.
        self._output_problem = self._ttk.Label(frame, wraplength=520)
        self._output_problem.grid(row=4, column=1, columnspan=2, sticky="w", padx=6)
        self._output_note = self._ttk.Label(frame, wraplength=520,
                                            foreground=self._palette.muted)
        self._output_note.grid(row=5, column=1, columnspan=2, sticky="w", padx=6, pady=(0, 8))

    def _folder_row(self, frame, row: int, label: str, var, title: str) -> tuple:
        """A labelled path field with a Browse button; returns the two widgets."""
        self._ttk.Label(frame, text=label).grid(row=row, column=0, sticky="w")
        entry = self._ttk.Entry(frame, textvariable=var)
        entry.grid(row=row, column=1, sticky="ew", padx=6)
        button = self._ttk.Button(frame, text="Browse...",
                                  command=lambda: self._browse(var, title))
        button.grid(row=row, column=2)
        return entry, button

    def _build_data_line(self, frame, icon_size: int) -> None:
        """Row 3, shown when the output folder is usable. The version and the
        export button appear only if it holds extracted data."""
        self._data_line = self._ttk.Frame(frame)
        self._data_line.grid(row=3, column=1, columnspan=2, sticky="w", padx=6, pady=(2, 2))
        self._data_label = self._ttk.Label(self._data_line, foreground=self._palette.muted)
        self._data_label.grid(row=0, column=0, padx=(0, 8))
        self._export_button = IconButton(self._tk, self._data_line, self._palette, icon_size,
                                         "export", "Export this data to an archive",
                                         self._export_data)
        self._export_button.widget.grid(row=0, column=1, padx=(0, 4))
        self._import_button = IconButton(self._tk, self._data_line, self._palette, icon_size,
                                         "import", "", self._import_data)
        self._import_button.widget.grid(row=0, column=2)

    def _build_buttons(self, frame) -> None:
        """Row 7, with the extractor's own format version at the left edge."""
        buttons = self._ttk.Frame(frame)
        buttons.grid(row=7, column=0, columnspan=3, sticky="e", pady=(0, 8))
        # A classic Tk button, because themed buttons ignore background colours
        # on some platforms.
        self._extract_button = self._tk.Button(buttons, text="Extract", relief="flat",
                                               borderwidth=0, padx=16, pady=4, cursor="hand2",
                                               command=self._start_extraction)
        self._extract_button.pack(side="left", padx=(0, 6))
        self._cancel_button = self._ttk.Button(buttons, text="Cancel", command=self._cancel)
        self._cancel_button.pack(side="left", padx=(0, 6))
        self._close_button = self._ttk.Button(buttons, text="Close", command=self._close)
        self._close_button.pack(side="left")
        self._ttk.Label(frame, text=f"Data Format v{FORMAT_VERSION}",
                        foreground=self._palette.muted).grid(
            row=7, column=0, columnspan=3, sticky="w", pady=(0, 8))

    def _build_progress(self, frame) -> None:
        """Rows 8 to 10: the progress bar, the status line and the log."""
        self._progress = self._ttk.Progressbar(frame, maximum=STEP_COUNT, mode="determinate")
        self._progress.grid(row=8, column=0, columnspan=3, sticky="ew")
        self._status = self._ttk.Label(frame, text="Ready.")
        self._status.grid(row=9, column=0, columnspan=3, sticky="w", pady=(4, 8))

        log_frame = self._ttk.Frame(frame)
        log_frame.grid(row=10, column=0, columnspan=3, sticky="nsew")
        # Not ScrolledText: its classic scrollbar can't be recoloured on Windows.
        self._log = self._tk.Text(log_frame, height=12, state="disabled", wrap="none",
                                  font="TkFixedFont", background=self._palette.field,
                                  foreground=self._palette.foreground)
        scrollbar = self._ttk.Scrollbar(log_frame, orient="vertical", command=self._log.yview)
        self._log.configure(yscrollcommand=scrollbar.set)
        scrollbar.pack(side="right", fill="y")
        self._log.pack(side="left", fill="both", expand=True)

    # --- Keeping the widgets current ---

    def _revalidate(self, reread: bool = False) -> None:
        """Checks both folders again. `reread` looks into the output folder even
        if its manifest seems unchanged."""
        p = self._palette
        self._game = _game_directory(self._game_var.get())
        if self._game is not None:
            self._game_status.configure(text="\u2713", foreground=p.ok,
                                        font=("TkDefaultFont", 12, "bold"))
        else:
            self._game_status.configure(text="No Trade Empires installation found.",
                                        foreground=p.error, font="TkDefaultFont")
        error, warning, note = _check_output_dir(self._output_var.get())
        self._output_ok = error is None
        self._output_problem.configure(text=error or warning or "",
                                       foreground=p.error if error else p.warning)
        self._output_note.configure(text=note or "")
        self._read_data_version(reread)
        self._refresh_data_line()
        self._refresh_controls()

    def _read_data_version(self, reread: bool) -> None:
        key = None
        if self._output_ok:
            path = _clean(self._output_var.get())
            try:
                stat = (path / MANIFEST_NAME).stat()
                key = (str(path), stat.st_mtime_ns, stat.st_size)
            except OSError:
                pass
        if reread or key != self._data_key:
            self._data_key = key
            self._data_version = data_version(path) if key else None

    def _refresh_data_line(self) -> None:
        if not self._output_ok:
            self._data_line.grid_remove()
            return
        self._data_line.grid()
        version = self._data_version
        if version is None:
            self._data_label.grid_remove()
            self._export_button.widget.grid_remove()
            self._import_button.tooltip = "Import an archive into this folder"
            return
        outdated = "" if version == FORMAT_VERSION else (" (out of date)" if version < FORMAT_VERSION else " (newer)")
        self._data_label.configure(text=f"Found: Data Format v{version}{outdated}")
        self._data_label.grid()
        self._export_button.widget.grid()
        self._import_button.tooltip = "Import an archive, replacing this data"

    def _refresh_controls(self) -> None:
        p = self._palette
        running = self._task is not None
        for widget in (*self._game_inputs, *self._output_inputs):
            widget.configure(state="disabled" if running else "normal")
        for button in (self._export_button, self._import_button):
            button.set_enabled(not running)
        if self._game is not None and self._output_ok and not running:
            self._extract_button.configure(state="normal", background=p.accent,
                                           foreground="white", activebackground=p.accent_active,
                                           activeforeground="white")
        else:
            self._extract_button.configure(state="disabled", background=p.disabled_button,
                                           disabledforeground=p.disabled_text)
        can_cancel = running and not self._cancelled.is_set()
        self._cancel_button.configure(state="normal" if can_cancel else "disabled")
        self._close_button.configure(state="normal" if self._finished else "disabled")

    def _set_status(self, text: str) -> None:
        self._status.configure(text=text)

    def _append_log(self, line: str) -> None:
        self._log.configure(state="normal")
        self._log.insert("end", line + "\n")
        self._log.see("end")
        self._log.configure(state="disabled")

    def _clear_log(self) -> None:
        self._log.configure(state="normal")
        self._log.delete("1.0", "end")
        self._log.configure(state="disabled")

    # --- What the buttons do ---

    def _browse(self, var, title: str) -> None:
        start = var.get().strip()
        if not start or not Path(start).is_dir():
            start = str(Path.home())
        chosen = self._filedialog.askdirectory(title=title, initialdir=start, parent=self._root)
        if chosen:
            var.set(chosen)

    def _start(self, task: _Task, work: Callable[[_Reporter], str]) -> None:
        """Puts the window into its busy state and does `work` on a worker thread."""
        self._task = task
        self._finished = False
        self._cancelled = threading.Event()
        self._step = ""
        self._progress.configure(value=0)
        self._set_status(task.status)
        self._clear_log()
        self._refresh_controls()
        reporter = _Reporter(self._events, self._cancelled)
        threading.Thread(target=_run_worker, args=(work, reporter), daemon=True).start()

    def _start_extraction(self) -> None:
        game = _game_directory(self._game_var.get())
        if game is None or not self._output_ok:
            return
        output_dir = _clean(self._output_var.get())
        _save_settings(str(game.path), str(output_dir))
        self._start(_EXTRACTION, lambda reporter: _extract(game, output_dir, reporter))

    def _export_data(self) -> None:
        if self._task is not None or self._data_version is None:
            return
        data_dir = _clean(self._output_var.get()).resolve()
        chosen = self._filedialog.asksaveasfilename(
            title="Export game data", parent=self._root, initialdir=str(data_dir.parent),
            initialfile=f"opente_game_data_v{self._data_version}.zip", defaultextension=".zip",
            filetypes=[("Zip archive", "*.zip")])
        if not chosen:
            return
        archive = Path(chosen)

        def work(reporter: _Reporter) -> str:
            count = export_archive(data_dir, archive, reporter.files)
            return f"Exported {count} files to {archive}"

        self._start(_EXPORT, work)

    def _import_data(self) -> None:
        if self._task is not None or not self._output_ok:
            return
        data_dir = _clean(self._output_var.get()).resolve()
        start = data_dir.parent if data_dir.parent.is_dir() else Path.home()
        chosen = self._filedialog.askopenfilename(
            title="Import game data", parent=self._root, initialdir=str(start),
            filetypes=[("Zip archive", "*.zip"), ("All files", "*.*")])
        if not chosen or not self._confirm_import(Path(chosen), data_dir):
            return
        archive = Path(chosen)

        def work(reporter: _Reporter) -> str:
            count = import_archive(archive, data_dir, reporter.files)
            return f"Imported {count} files into {data_dir}"

        self._start(_IMPORT, work)

    def _confirm_import(self, archive: Path, data_dir: Path) -> bool:
        """Checks the archive and asks whether to go ahead with it."""
        try:
            version = archive_version(archive)
        except (ArchiveError, OSError) as e:
            self._messagebox.showerror(_TITLE, f"Can't import {archive.name}.\n\n{e}",
                                       parent=self._root)
            return False
        if data_dir.is_dir() and any(data_dir.iterdir()):
            question = (f"Replace everything in {data_dir} with the data in {archive.name} "
                        f"(format v{version})?")
        else:
            question = f"Import {archive.name} (format v{version}) into {data_dir}?"
        if version != FORMAT_VERSION:
            question += (f"\n\nThis extractor writes format v{FORMAT_VERSION}, so the game "
                         "that goes with it won't load the imported data.")
        return self._messagebox.askyesno(_TITLE, question, icon="warning", default="no",
                                         parent=self._root)

    def _cancel(self) -> None:
        if self._task is not None and not self._cancelled.is_set():
            self._cancelled.set()
            self._set_status("Cancelling...")
            self._refresh_controls()

    def _close(self) -> None:
        if self._task is not None:
            if not self._task.leaves_partial_output:
                # Quitting mid-copy would leave temporary files behind.
                self._messagebox.showinfo(
                    _TITLE,
                    f"{self._task.name} is still running. Wait for it, or press Cancel first.",
                    parent=self._root)
                return
            if not self._messagebox.askyesno(
                    _TITLE,
                    f"{self._task.name} is still running. Quit anyway? The output folder will "
                    "be incomplete.",
                    parent=self._root):
                return
            self._cancelled.set()
        self._root.destroy()

    # --- Events from the worker thread ---

    def _poll(self) -> None:
        handlers = {
            "log": self._append_log,
            "step": self._on_step,
            "detail": self._on_detail,
            "percent": self._on_percent,
            "finished": self._on_finished,
            "cancelled": self._on_cancelled,
            "failed": self._on_failed,
        }
        # Progress still queued from before a cancel was noticed is dropped.
        progress = ("step", "detail", "percent")
        with contextlib.suppress(queue.Empty):
            while True:
                kind, *values = self._events.get_nowait()
                if not (kind in progress and self._cancelled.is_set()):
                    handlers[kind](*values)
        self._root.after(_POLL_MS, self._poll)

    def _on_step(self, step: int, total: int, label: str, fraction: float) -> None:
        done = label == "Done"
        self._progress.configure(value=step if done else step - 1 + fraction)
        text = "Done." if done else f"Step {step} of {total}: {label}"
        if text != self._step:  # a new step, not progress within one
            self._step = text
            self._set_status(text)

    def _on_detail(self, text: str) -> None:
        self._set_status(f"{self._step}  -  {text}")

    def _on_percent(self, percent: int) -> None:
        self._set_status(f"{self._task.status} {percent}%")
        self._progress.configure(value=percent / 100 * STEP_COUNT)

    def _end_task(self) -> _Task:
        """Takes the window out of its busy state; returns the task that was running."""
        task, self._task = self._task, None
        self._revalidate(reread=True)
        return task

    def _on_finished(self, message: str) -> None:
        self._finished = True
        self._end_task()
        self._progress.configure(value=STEP_COUNT)
        self._append_log(message)
        self._set_status(f"Finished. {message}")

    def _on_cancelled(self) -> None:
        task = self._end_task()
        self._append_log(f"{task.name} cancelled.")
        self._set_status("Cancelled. The output folder may be incomplete."
                         if task.leaves_partial_output else "Cancelled. Nothing was changed.")

    def _on_failed(self, message: str) -> None:
        task = self._end_task()
        self._set_status(f"{task.name} failed.")
        self._messagebox.showerror(
            _TITLE, f"{task.name} failed.\n\n{message}\n\nSee the log for details.",
            parent=self._root)


def run_gui(game_dir: str | None = None, output: str | None = None) -> int:
    """Opens the extractor window and blocks until it is closed."""
    _ExtractorWindow(game_dir, output).show()
    return 0


if __name__ == "__main__":
    sys.exit(run_gui())
