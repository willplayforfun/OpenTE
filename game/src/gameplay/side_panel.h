#pragma once

#include <string>

namespace opente::gameplay {

/// A panel down the left side of the terrain view, opened by a button of the
/// bottom bar. The scene has at most one open at a time.
class SidePanel {
public:
    virtual ~SidePanel() = default;

    /// Opens the panel on a UI canvas of this size, if it is not open yet.
    virtual void open_panel(int canvas_w, int canvas_h) = 0;
    virtual void close_panel() = 0;
    virtual bool panel_open() const = 0;
    /// The panel's right edge on the UI canvas, 0 while it is closed.
    virtual int panel_right() const = 0;
    /// The bottom bar's text for a point of the UI canvas, "" if there is none.
    virtual std::string hint(int /*x*/, int /*y*/) const { return ""; }
};

}  // namespace opente::gameplay
