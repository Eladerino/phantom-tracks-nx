// A touch screen read as a list of fingers once a loop, turned into finger-down, moved and lifted. For the Switch: its
// SDL sends no finger-up and a finger-down only once the finger moves, so the frontend asks the console itself (libnx)
// and gives the result to the same code as SDL's finger events elsewhere. No SDL and no libnx here
// (tests/test_minimap.cpp).
#pragma once

#include <algorithm>
#include <cstdint>

namespace ntr {

struct PolledFinger {
    uint64_t id = 0;
    float x = 0, y = 0;  // window pixels
};

class TouchPoll {
public:
    enum class Event { Down, Move, Up };
    static constexpr int kMax = 16;  // (the console's own most)

    // `now`: the fingers on the screen. Calls emit(Event, const PolledFinger&): the lifted ones first, where they last
    // were, so a finger that takes another's place is a new one; then the moved and the new ones.
    template <class F>
    void frame(const PolledFinger* now, int count, F emit) {
        count = std::clamp(count, 0, kMax);
        const PolledFinger* const end = now + count;
        const auto in = [](const PolledFinger* a, const PolledFinger* b, uint64_t id) {
            return std::find_if(a, b, [&](const PolledFinger& f) { return f.id == id; });
        };
        for (int i = 0; i < count_; i++)
            if (in(now, end, last_[i].id) == end) emit(Event::Up, last_[i]);
        for (const PolledFinger* f = now; f != end; ++f) {
            const PolledFinger* was = in(last_, last_ + count_, f->id);
            if (was == last_ + count_) emit(Event::Down, *f);
            else if (was->x != f->x || was->y != f->y) emit(Event::Move, *f);
        }
        std::copy(now, end, last_);
        count_ = count;
    }

private:
    PolledFinger last_[kMax];
    int count_ = 0;
};

}  // namespace ntr
