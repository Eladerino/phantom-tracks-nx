// VSync (Graphics, PC only, off by default): the picture's swap waits for the monitor, so no picture is torn. The game
// still paces itself to the DS's 59.83 Hz: these are the rules that keep the monitor's wait from slowing it down.
#pragma once

#include <algorithm>

namespace ntr {

// Whether the swap waits now. Not while the game runs free of the clock (fast-forward, unpaced, a developer speed), and
// not on a monitor slower than the DS (50 Hz, or a laptop's 48): waiting there would slow the game. `refresh`: the
// monitor's rate, 0 when it is not known (then as asked).
inline bool vsync_waits(bool setting, bool runs_free, double refresh) {
#ifdef __ANDROID__
    (void)setting, (void)runs_free, (void)refresh;
    return false;  // (Android shows a picture only between two refreshes whatever we ask)
#else
    constexpr double kSlowest = 59.85;  // (59.94 Hz monitors are fine; the DS is 59.83)
    return setting && !runs_free && (refresh <= 0 || refresh >= kSlowest);
#endif
}

// The pictures between two game frames (3D frame rate 120 to 240) while the swap waits: a monitor takes only so many,
// and one too many would hold up the game's next frame. Times in seconds, on any one clock.
class SwapBudget {
public:
    void set_refresh(double hz) { period_ = 1.0 / (hz > 0 ? hz : 60.0); }
    double hz() const { return 1.0 / period_; }

    // A picture was handed over at `t`: the monitor is taken until the refresh after it.
    void shown(double t) { free_ = std::min(std::max(free_, t) + period_, t + 3 * period_); }

    // Room for one more at `t`, with the game's next frame due at `next`? It may run a little past it: the rates are
    // not multiples of each other, and the next frame makes it up.
    bool fits(double t, double next) const { return std::max(free_, t) + period_ <= next + 0.75 * period_; }

private:
    double period_ = 1.0 / 60.0;
    double free_ = 0;
};

}  // namespace ntr
