"""Light and dark colours for the extractor window.

The window follows the desktop's light/dark setting as it is when the window
opens. In light mode Tk's native theme is left alone; in dark mode the themed
widgets are switched to "clam", the built-in theme that honours custom colours
on every platform.
"""
from __future__ import annotations

import os
import subprocess
import sys
from dataclasses import dataclass


@dataclass(frozen=True)
class Palette:
    """The colours the window sets itself, rather than leaving to the theme."""

    dark: bool
    background: str
    foreground: str
    field: str
    muted: str
    ok: str
    error: str
    warning: str
    accent: str
    accent_active: str
    button: str
    button_active: str
    border: str
    disabled_button: str
    disabled_text: str


_LIGHT = Palette(
    dark=False, background="#f0f0f0", foreground="#000000", field="#ffffff",
    muted="#777777", ok="#1b8a3a", error="#b00020", warning="#c76a00",
    accent="#1a73e8", accent_active="#1558b8", button="#e1e1e1",
    button_active="#cfe4fa", border="#adadad", disabled_button="#d9d9d9",
    disabled_text="#8a8a8a",
)

_DARK = Palette(
    dark=True, background="#1f1f1f", foreground="#e6e6e6", field="#2b2b2b",
    muted="#9a9a9a", ok="#5fd07a", error="#ff6b7d", warning="#ffa94d",
    accent="#1a73e8", accent_active="#3b8bf0", button="#333333",
    button_active="#444444", border="#4a4a4a", disabled_button="#2e2e2e",
    disabled_text="#6e6e6e",
)


def _command_output(*command: str) -> str:
    try:
        return subprocess.run(command, capture_output=True, text=True, timeout=2,
                              check=False).stdout.strip()
    except (OSError, subprocess.SubprocessError):
        return ""


def system_prefers_dark() -> bool:
    """True if the desktop is set to a dark appearance; False if unknown."""
    if sys.platform == "win32":
        import winreg
        try:
            with winreg.OpenKey(
                    winreg.HKEY_CURRENT_USER,
                    r"Software\Microsoft\Windows\CurrentVersion\Themes\Personalize") as key:
                return winreg.QueryValueEx(key, "AppsUseLightTheme")[0] == 0
        except OSError:
            return False
    if sys.platform == "darwin":
        # The key only exists while dark appearance is on.
        return _command_output("defaults", "read", "-g", "AppleInterfaceStyle") == "Dark"
    if os.environ.get("GTK_THEME"):
        return "dark" in os.environ["GTK_THEME"].lower()
    schema = "org.gnome.desktop.interface"
    if "prefer-dark" in _command_output("gsettings", "get", schema, "color-scheme"):
        return True
    return "dark" in _command_output("gsettings", "get", schema, "gtk-theme").lower()


def _darken_title_bar(root) -> None:
    """Asks Windows for a dark title bar; older versions simply ignore it."""
    if sys.platform != "win32":
        return
    try:
        import ctypes
        root.update_idletasks()
        window = ctypes.windll.user32.GetParent(root.winfo_id())
        enabled = ctypes.c_int(1)
        # 20 is DWMWA_USE_IMMERSIVE_DARK_MODE; early Windows 10 builds used 19.
        for attribute in (20, 19):
            if ctypes.windll.dwmapi.DwmSetWindowAttribute(
                    ctypes.c_void_p(window), attribute, ctypes.byref(enabled),
                    ctypes.sizeof(enabled)) == 0:
                break
    except (AttributeError, OSError):
        pass


def apply_theme(root, ttk) -> Palette:
    """Themes the window to match the desktop and returns the colours in use.

    Call before creating any widgets.
    """
    style = ttk.Style(root)
    if not system_prefers_dark():
        background = style.lookup("TFrame", "background") or _LIGHT.background
        return Palette(**{**_LIGHT.__dict__, "background": background})

    p = _DARK
    # Covers the classic widgets, including Tk's own dialogs where the
    # platform doesn't provide native ones.
    root.tk_setPalette(background=p.background, foreground=p.foreground,
                       activeBackground=p.button_active, activeForeground=p.foreground,
                       selectBackground=p.accent, selectForeground="#ffffff",
                       insertBackground=p.foreground, disabledForeground=p.disabled_text,
                       highlightBackground=p.background, troughColor=p.field)
    style.theme_use("clam")
    style.configure(".", background=p.background, foreground=p.foreground,
                    fieldbackground=p.field, bordercolor=p.border,
                    lightcolor=p.background, darkcolor=p.background,
                    troughcolor=p.field, insertcolor=p.foreground,
                    selectbackground=p.accent, selectforeground="#ffffff")
    style.configure("TButton", background=p.button, lightcolor=p.button, darkcolor=p.button)
    style.map("TButton",
              background=[("disabled", p.disabled_button), ("active", p.button_active)],
              lightcolor=[("disabled", p.disabled_button), ("active", p.button_active)],
              darkcolor=[("disabled", p.disabled_button), ("active", p.button_active)],
              foreground=[("disabled", p.disabled_text)])
    style.configure("TEntry", lightcolor=p.field)
    style.map("TEntry",
              fieldbackground=[("disabled", p.background)],
              foreground=[("disabled", p.disabled_text)],
              bordercolor=[("focus", p.accent)])
    style.configure("Horizontal.TProgressbar", background=p.accent,
                    lightcolor=p.accent, darkcolor=p.accent)
    for orientation in ("Vertical.TScrollbar", "Horizontal.TScrollbar"):
        style.configure(orientation, background=p.button, lightcolor=p.button,
                        darkcolor=p.button, arrowcolor=p.foreground)
        # "disabled" is the state while there is nothing to scroll.
        style.map(orientation,
                  background=[("disabled", p.disabled_button), ("active", p.button_active)],
                  arrowcolor=[("disabled", p.disabled_text)])
    _darken_title_bar(root)
    return p
