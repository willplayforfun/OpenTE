#pragma once

namespace opente::ui {

/// Paces a control that repeats while it is held down: once more after a first
/// delay, then at a faster rate.
class HoldRepeat {
public:
    /// The control has been pressed, and has acted once.
    void start() { wait_ = kFirstDelay; }
    /// Whether to act again. Call once a frame while the pointer is on the held
    /// control, with the seconds since the last frame.
    bool due(float dt) {
        wait_ -= dt;
        if (wait_ > 0.0f) return false;
        wait_ = kNextDelay;
        return true;
    }

private:
    static constexpr float kFirstDelay = 0.3f;  // seconds
    static constexpr float kNextDelay = 0.06f;

    float wait_ = 0.0f;
};

}  // namespace opente::ui
