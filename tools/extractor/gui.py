"""A small window for running the extractor.

The user picks their Trade Empires directory (checked as they type or
browse) and, optionally, a different output directory, then presses
Extract. A progress bar, the current step and the extractor's log output
show how far along it is.

The extraction runs on a worker thread; it talks to the window only through
a queue that the window polls, because Tk widgets must be touched from the
main thread alone.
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
from pathlib import Path

from .game_directory import find_game_directory
from .main import STEP_COUNT, ExtractionCancelled, run
from .manifest import FORMAT_VERSION


class GuiUnavailable(Exception):
    """Tk is not installed, or no display could be opened."""


_POLL_MS = 50
_DEFAULT_OUTPUT = "game_data"


class _QueueWriter:
    """File-like object that forwards output to a queue.

    A complete line becomes a ("log", text) event. Text ended by a carriage
    return is an in-place status update (the extractor prints these for its
    long loops), so it becomes a ("detail", text) event instead of filling
    the log with hundreds of overwritten lines.
    """

    def __init__(self, sink: "queue.Queue[tuple]", cancel: threading.Event | None = None) -> None:
        self._sink = sink
        self._cancel = cancel
        self._line = ""

    def write(self, text: str) -> int:
        if self._cancel is not None and self._cancel.is_set():
            raise ExtractionCancelled()
        for token in re.split(r"(\r|\n)", text):
            if token == "\n":
                self._sink.put(("log", self._line))
                self._line = ""
            elif token == "\r":
                if self._line.strip():
                    self._sink.put(("detail", self._line.strip()))
                self._line = ""
            else:
                self._line += token
        return len(text)

    def flush(self) -> None:
        # Text without a line ending yet stays buffered until it is finished.
        pass

    def finish(self) -> None:
        if self._line.strip():
            self._sink.put(("log", self._line))
        self._line = ""


def _import_tk():
    try:
        import tkinter as tk
        from tkinter import filedialog, messagebox, scrolledtext, ttk
    except ImportError as e:  # Tk is an optional part of some Python installs
        raise GuiUnavailable("tkinter is not installed") from e
    return tk, filedialog, messagebox, scrolledtext, ttk


_OUTPUT_DIR_NAME = "game_data"
# File names of the game executable; the game looks for `game_data` next to
# its executable or one level above the folder holding it.
_GAME_BINARIES = ("opente", "opente.exe")

_GREEN = "#1b8a3a"
_RED = "#b00020"
_ORANGE = "#c76a00"
_GREY = "#777777"
_BLUE = "#1a73e8"
_BLUE_ACTIVE = "#1558b8"


_ICON_NAME = "OpenTE.ico"
_PNG_SIGNATURE = b"\x89PNG\r\n\x1a\n"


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
        width, _h, _c, _r, _planes, _bpp, size, offset = struct.unpack_from("<BBBBHHII", ico, 6 + 16 * i)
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


def _clean(text: str) -> Path:
    return Path(text.strip().strip('"')).expanduser()


def _check_game_dir(text: str) -> bool:
    """True if `text` is (or contains) a Trade Empires installation."""
    if not text.strip():
        return False
    path = _clean(text)
    return path.is_dir() and find_game_directory(path) is not None


def _has_game_binary(directory: Path) -> bool:
    return any((directory / name).is_file() for name in _GAME_BINARIES)


def _beside_game(output: Path) -> bool:
    """True if the game would find `output` as its `game_data` folder.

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
    if path.name != _OUTPUT_DIR_NAME:
        return f'The output folder must be named "{_OUTPUT_DIR_NAME}" so OpenTE can find it.', None, None
    warning = None
    if not _beside_game(path):
        warning = (f"{_OUTPUT_DIR_NAME} will not be placed properly relative to an OpenTE "
                   "installation.")
    note = None if path.exists() else "Folder will be created."
    return None, warning, note


def run_gui(game_dir: str | None = None, output: str | None = None) -> int:
    """Opens the extractor window and blocks until it is closed."""
    tk, filedialog, messagebox, scrolledtext, ttk = _import_tk()

    try:
        root = tk.Tk()
    except tk.TclError as e:
        raise GuiUnavailable(str(e)) from e

    root.title("OpenTE Extractor")
    _set_window_icon(root, tk)
    root.minsize(560, 420)

    # Folders given on the command line win over the ones remembered from last time.
    saved = _load_settings()
    game_var = tk.StringVar(value=game_dir or saved.get("game_dir", ""))
    out_var = tk.StringVar(value=output or saved.get("output_dir")
                           or str(Path(_DEFAULT_OUTPUT).resolve()))
    out_problem = tk.StringVar()
    out_note = tk.StringVar()
    step_var = tk.StringVar(value="Ready.")

    events: "queue.Queue[tuple]" = queue.Queue()
    state = {"running": False, "finished": False, "cancelling": False, "game_ok": False, "out_ok": False,
             "step": "", "detail": ""}

    frame = ttk.Frame(root, padding=12)
    frame.pack(fill="both", expand=True)
    frame.columnconfigure(1, weight=1)
    frame.rowconfigure(9, weight=1)

    def browse(var: "tk.StringVar", title: str) -> None:
        start = var.get().strip() or str(Path.home())
        if not Path(start).is_dir():
            start = str(Path.home())
        chosen = filedialog.askdirectory(title=title, initialdir=start, parent=root)
        if chosen:
            var.set(chosen)

    ttk.Label(frame, text="Trade Empires folder").grid(row=0, column=0, sticky="w")
    game_entry = ttk.Entry(frame, textvariable=game_var)
    game_entry.grid(row=0, column=1, sticky="ew", padx=6)
    game_browse = ttk.Button(frame, text="Browse...",
                             command=lambda: browse(game_var, "Select your Trade Empires folder"))
    game_browse.grid(row=0, column=2)
    game_status = ttk.Label(frame)
    game_status.grid(row=1, column=1, columnspan=2, sticky="w", padx=6, pady=(0, 8))

    ttk.Label(frame, text="Output folder").grid(row=2, column=0, sticky="w")
    out_entry = ttk.Entry(frame, textvariable=out_var)
    out_entry.grid(row=2, column=1, sticky="ew", padx=6)
    out_browse = ttk.Button(frame, text="Browse...",
                            command=lambda: browse(out_var, "Select the output folder"))
    out_browse.grid(row=2, column=2)
    # Two fixed rows (rather than showing/hiding labels) so the layout
    # doesn't jump as messages come and go.
    out_problem_label = ttk.Label(frame, textvariable=out_problem, wraplength=520)
    out_problem_label.grid(row=3, column=1, columnspan=2, sticky="w", padx=6)
    ttk.Label(frame, textvariable=out_note, wraplength=520, foreground=_GREY).grid(
        row=4, column=1, columnspan=2, sticky="w", padx=6, pady=(0, 8))

    ttk.Separator(frame, orient="horizontal").grid(row=5, column=0, columnspan=3,
                                                   sticky="ew", pady=(0, 8))

    buttons = ttk.Frame(frame)
    buttons.grid(row=6, column=0, columnspan=3, sticky="e", pady=(0, 8))
    # A classic Tk button, because themed buttons ignore background colours
    # on some platforms.
    extract_button = tk.Button(buttons, text="Extract", relief="flat", borderwidth=0,
                               padx=16, pady=4, cursor="hand2")
    extract_button.pack(side="left", padx=(0, 6))
    cancel_button = ttk.Button(buttons, text="Cancel", command=lambda: cancel())
    cancel_button.pack(side="left", padx=(0, 6))
    close_button = ttk.Button(buttons, text="Close", command=lambda: on_close())
    close_button.pack(side="left")
    # Shares the buttons' row, at the left edge.
    ttk.Label(frame, text=f"Data Format v{FORMAT_VERSION}", foreground=_GREY).grid(
        row=6, column=0, columnspan=3, sticky="w", pady=(0, 8))

    progress = ttk.Progressbar(frame, maximum=STEP_COUNT, mode="determinate")
    progress.grid(row=7, column=0, columnspan=3, sticky="ew")
    ttk.Label(frame, textvariable=step_var).grid(row=8, column=0, columnspan=3,
                                                 sticky="w", pady=(4, 8))

    log = scrolledtext.ScrolledText(frame, height=12, state="disabled", wrap="none",
                                    font="TkFixedFont")
    log.grid(row=9, column=0, columnspan=3, sticky="nsew")

    def append_log(line: str) -> None:
        log.configure(state="normal")
        log.insert("end", line + "\n")
        log.see("end")
        log.configure(state="disabled")

    def refresh_controls() -> None:
        running = state["running"]
        entry_state = "disabled" if running else "normal"
        for widget in (game_entry, out_entry):
            widget.configure(state=entry_state)
        for widget in (game_browse, out_browse):
            widget.configure(state="disabled" if running else "normal")
        can_start = state["game_ok"] and state["out_ok"] and not running
        if can_start:
            extract_button.configure(state="normal", background=_BLUE, foreground="white",
                                     activebackground=_BLUE_ACTIVE, activeforeground="white")
        else:
            extract_button.configure(state="disabled", background="#d9d9d9",
                                     disabledforeground="#8a8a8a")
        cancel_button.configure(
            state="normal" if running and not state["cancelling"] else "disabled")
        close_button.configure(state="normal" if state["finished"] else "disabled")

    def revalidate(*_args) -> None:
        state["game_ok"] = _check_game_dir(game_var.get())
        if state["game_ok"]:
            game_status.configure(text="\u2713", foreground=_GREEN,
                                  font=("TkDefaultFont", 12, "bold"))
        else:
            game_status.configure(text="No Trade Empires installation found.",
                                  foreground=_RED, font="TkDefaultFont")
        error, warning, note = _check_output_dir(out_var.get())
        state["out_ok"] = error is None
        out_problem.set(error or warning or "")
        out_problem_label.configure(foreground=_RED if error else _ORANGE)
        out_note.set(note or "")
        refresh_controls()

    game_var.trace_add("write", revalidate)
    out_var.trace_add("write", revalidate)

    cancel_flag = {"event": threading.Event()}

    def worker(found, output_dir: Path, cancel_event: threading.Event) -> None:
        writer = _QueueWriter(events, cancel_event)

        def report(step: int, total: int, label: str, fraction: float) -> None:
            if cancel_event.is_set():
                raise ExtractionCancelled()
            events.put(("step", step, total, label, fraction))

        try:
            with contextlib.redirect_stdout(writer), contextlib.redirect_stderr(writer):
                run(found, output_dir, progress=report)
            writer.finish()
            events.put(("done", output_dir))
        except ExtractionCancelled:
            events.put(("cancelled", output_dir))
        except Exception as e:  # report anything, so the window never just hangs
            writer.finish()
            for line in traceback.format_exc().rstrip().split("\n"):
                events.put(("log", line))
            events.put(("failed", f"{type(e).__name__}: {e}"))

    def start() -> None:
        found = find_game_directory(Path(game_var.get().strip().strip('"')).expanduser())
        if found is None or not state["out_ok"]:
            return
        output_dir = Path(out_var.get().strip().strip('"')).expanduser()
        _save_settings(str(found.path), str(output_dir))
        state["running"] = True
        state["finished"] = False
        state["cancelling"] = False
        progress.configure(value=0)
        step_var.set("Starting...")
        log.configure(state="normal")
        log.delete("1.0", "end")
        log.configure(state="disabled")
        refresh_controls()
        cancel_flag["event"] = threading.Event()
        threading.Thread(target=worker, args=(found, output_dir, cancel_flag["event"]),
                         daemon=True).start()

    def cancel() -> None:
        if state["running"] and not state["cancelling"]:
            state["cancelling"] = True
            cancel_flag["event"].set()
            step_var.set("Cancelling...")
            refresh_controls()

    extract_button.configure(command=start)

    def poll() -> None:
        try:
            while True:
                event = events.get_nowait()
                kind = event[0]
                if kind == "log":
                    append_log(event[1])
                elif kind in ("step", "detail") and state["cancelling"]:
                    pass  # progress still queued from before the cancel was noticed
                elif kind == "step":
                    _, step, total, label, fraction = event
                    progress.configure(value=step if label == "Done" else step - 1 + fraction)
                    text = "Done." if label == "Done" else f"Step {step} of {total}: {label}"
                    if text != state["step"]:  # a new step, not progress within one
                        state["step"] = text
                        state["detail"] = ""
                        step_var.set(text)
                elif kind == "detail":
                    state["detail"] = event[1]
                    step_var.set(f"{state['step']}  -  {event[1]}")
                elif kind == "done":
                    state["running"] = False
                    state["finished"] = True
                    progress.configure(value=STEP_COUNT)
                    step_var.set(f"Finished. Data written to {event[1]}")
                    revalidate()
                elif kind == "cancelled":
                    state["running"] = False
                    state["cancelling"] = False
                    append_log("Extraction cancelled.")
                    step_var.set("Cancelled. The output folder may be incomplete.")
                    revalidate()
                elif kind == "failed":
                    state["running"] = False
                    step_var.set("Extraction failed.")
                    revalidate()
                    messagebox.showerror("OpenTE Extractor",
                                         f"Extraction failed.\n\n{event[1]}\n\nSee the log for details.",
                                         parent=root)
        except queue.Empty:
            pass
        root.after(_POLL_MS, poll)

    def on_close() -> None:
        if state["running"]:
            if not messagebox.askyesno(
                    "OpenTE Extractor",
                    "Extraction is still running. Quit anyway? The output folder will be incomplete.",
                    parent=root):
                return
            cancel_flag["event"].set()
        root.destroy()

    root.protocol("WM_DELETE_WINDOW", on_close)

    revalidate()
    poll()
    root.mainloop()
    return 0


if __name__ == "__main__":
    sys.exit(run_gui())
