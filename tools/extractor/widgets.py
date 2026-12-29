"""Small widgets Tk doesn't provide: a square icon button with a tooltip."""
from __future__ import annotations

from typing import Callable

from .theme import Palette


class IconButton:
    """A square button showing an arrow leaving ("export") or entering
    ("import") a tray. Drawn on a canvas, so it needs no image files and takes
    the window's colours. It can be reached with Tab and pressed with Space or
    Return.
    """

    def __init__(self, tk, parent, palette: Palette, size: int, icon: str, tooltip: str,
                 command: Callable[[], None]) -> None:
        self._tk = tk
        self._palette = palette
        self._size = size
        self._icon = icon
        self.tooltip = tooltip  # may be changed at any time
        self._command = command
        self._enabled = True
        self._hover = False
        self._focused = False
        self._tip = None
        self.widget = tk.Canvas(parent, width=size, height=size, highlightthickness=0,
                                borderwidth=0, cursor="hand2", takefocus=True)
        self.widget.bind("<Enter>", lambda _e: self._set_hover(True))
        self.widget.bind("<Leave>", lambda _e: self._set_hover(False))
        self.widget.bind("<FocusIn>", lambda _e: self._set_focus(True))
        self.widget.bind("<FocusOut>", lambda _e: self._set_focus(False))
        self.widget.bind("<ButtonRelease-1>", self._release)
        self.widget.bind("<space>", lambda _e: self._press())
        self.widget.bind("<Return>", lambda _e: self._press())
        self._draw()

    def set_enabled(self, enabled: bool) -> None:
        self._enabled = enabled
        self.widget.configure(cursor="hand2" if enabled else "", takefocus=enabled)
        self._draw()

    def _press(self) -> None:
        if self._enabled:
            self._hide_tip()
            self._command()

    def _release(self, event) -> None:
        # Dragging off the button before letting go cancels the click.
        if 0 <= event.x < self._size and 0 <= event.y < self._size:
            self._press()

    def _set_focus(self, focused: bool) -> None:
        self._focused = focused
        self._draw()

    def _set_hover(self, hover: bool) -> None:
        self._hover = hover
        self._draw()
        if hover:
            self._show_tip()
        else:
            self._hide_tip()

    def _show_tip(self) -> None:
        self._hide_tip()
        p = self._palette
        self._tip = self._tk.Toplevel(self.widget)
        self._tip.overrideredirect(True)
        self._tk.Label(self._tip, text=self.tooltip, background=p.field, foreground=p.foreground,
                       relief="solid", borderwidth=1, padx=6, pady=2).pack()
        x = self.widget.winfo_rootx()
        y = self.widget.winfo_rooty() + self._size + 4
        self._tip.geometry(f"+{x}+{y}")

    def _hide_tip(self) -> None:
        if self._tip is not None:
            self._tip.destroy()
            self._tip = None

    def _draw(self) -> None:
        p = self._palette
        canvas, size = self.widget, self._size
        canvas.delete("all")
        active = self._enabled and self._hover
        fill = p.button_active if active else p.button if self._enabled else p.disabled_button
        outline = p.accent if self._enabled and self._focused else p.border
        canvas.configure(background=fill)
        canvas.create_rectangle(0, 0, size - 1, size - 1, fill=fill, outline=outline)

        ink = p.foreground if self._enabled else p.disabled_text
        stroke = max(1, round(size / 14))

        def at(*points: float) -> list[float]:
            return [value * size for value in points]

        canvas.create_line(at(0.22, 0.60, 0.22, 0.78, 0.78, 0.78, 0.78, 0.60),
                           fill=ink, width=stroke)
        tail, head = (0.62, 0.18) if self._icon == "export" else (0.18, 0.62)
        barb = head + (0.18 if head < tail else -0.18)
        canvas.create_line(at(0.5, tail, 0.5, head), fill=ink, width=stroke)
        canvas.create_line(at(0.32, barb, 0.5, head, 0.68, barb), fill=ink, width=stroke)
