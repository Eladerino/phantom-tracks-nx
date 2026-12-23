// Fast travel in Spirit Tracks (fast_travel.hpp): to any Warp Gate the player has opened, by the game's own gate: the
// train is given the event a gate gives it, plays its own way into the light where it stands on the rails, and comes out
// of the gate chosen. A gate and its partner open together, by one AdventureFlag (the whistle blown at a gate): the
// eight flags are 0x183 to 0x18A, and only their gates can be chosen.
//
// The game's side (USA addresses, the release the adventure menu is for; the gates' WARP and PLYR entries from the
// realms' own maps, t_area0 to t_area3):
//   *(*0x027E0CE0 + 0x38)   the train: +0x04 its state now, +0x08 the next, +0x13C the EntranceInfo it leaves by
//   ov026 0x020DEA58        the train's trigger events (r0 train, r2 the trigger: s8 +7 the kind, 41 a gate; +8 the
//                           gate's WARP id << 16); in a state that takes no gate it does nothing
//   ov026 0x02138E44        the state "driving", stopped or not: the only one a warp starts from
//   ov026 0x02138ED4        the state "into a gate", which the event sets as the next
#pragma once

#include <cstdint>
#include <functional>
#include <vector>

#include "fast_travel.hpp"

struct NtrCpu;

namespace st::travel {

using Peek = std::function<uint32_t(uint32_t)>;

constexpr uint32_t kTrainNow = 0x04, kTrainNext = 0x08;  // (the train's state, and the next)
constexpr uint32_t kTrainDriving = 0x02138E44;

constexpr int kGateFlag0 = 0x183, kGatePairs = 8, kGates = 16;
struct Gate {
    int flag;            // AdventureFlag: open, with its partner
    int realm;           // scene t_area0 + realm: 0 Forest, 1 Snow, 2 Ocean, 3 Fire
    int spawn;           // where a train comes out of it (the realm's PLYR entry)
    int warp;            // its own WARP entry in its realm's map (the way to its partner)
    const char* name;    // where it is, by the nearest place on the Rail Map
};
const Gate& gate(int id);
const char* realm_name(int realm);

class GateTravel final : public ntr::IFastTravelAdapter {
public:
    // What the frontend knows of the game, set each frame before TickFrame.
    struct Now {
        bool driving = false;  // on the Spirit Train
        bool free = false;     // the train's own Menu bar is the player's (no scene, talk, song, touch)
        int scene = -1;        // (st_scenes.hpp)
    };
    explicit GateTravel(Peek peek) : peek_(std::move(peek)) {}
    void set_now(const Now& n) { now_ = n; }

    bool CanFastTravelNow() const override { return !*WhyNot(); }
    const char* WhyNot() const override;
    const char* LockedHint() const override { return "Open this Warp Gate with the train's whistle first."; }
    std::vector<ntr::FastTravelDestination> GetDestinations() const override;
    bool StartWarp(int dest_id) override;
    void TickFrame() override;
    bool IsWarpInProgress() const override { return step_ != Step::Idle; }
    void cancel();

private:
    enum class Step { Idle, Ask, Leave };
    bool unlocked(int id) const;
    bool on_the_rails() const;
    Peek peek_;
    Now now_;
    Step step_ = Step::Idle;
    int id_ = -1, frames_ = 0;
    bool left_ = false;  // (the realm it left from is gone: the next one is loading)
};

// The request for the game's side: queued by StartWarp, taken by the hook on the adventure update (once a game frame).
struct Request {
    int warp = 0;             // a WARP entry of the realm the train is in: the gate it goes into
    int scene = 0, spawn = 0; // where it comes out
};
enum class Answer { Waiting, Taken, Refused };
void ask(const Request& r);
bool take(Request& r);  // (the hook's)
void answer(Answer a);
Answer answered();
void drop();
void guest_update(NtrCpu* c);  // (st_fast_travel_hook.cpp)

}  // namespace st::travel
