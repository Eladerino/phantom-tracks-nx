// Fast travel by the Warp Gates (st_fast_travel.hpp).
#include "st_fast_travel.hpp"

#include <cstdio>
#include <string_view>

#include "st_scenes.hpp"
#include "st_showcase.hpp"

namespace st::travel {

namespace {
constexpr int kAskFrames = 30, kLeaveFrames = 1200;  // (then the controls go back regardless)

// The rows' order: the realms as they lie on the Rail Map (Snow and Fire above, Forest and Ocean below).
constexpr Gate kGateList[kGates] = {
    {0x189, 1, 13, 0x11, "North of Wellspring Station"},
    {0x185, 1, 12, 0x10, "East of Wellspring Station"},
    {0x184, 1, 11, 0x0F, "Bridge Worker's Home"},
    {0x183, 1, 10, 0x0E, "Anouki Village"},
    {0x186, 3, 18, 0x17, "Goron Village"},
    {0x189, 3, 20, 0x18, "Fire Temple"},
    {0x187, 3, 19, 0x16, "South of Fire Sanctuary"},
    {0x183, 0, 10, 0x11, "North of Whittleton"},
    {0x18A, 0, 13, 0x14, "South of Whittleton"},
    {0x186, 0, 12, 0x13, "South of Forest Sanctuary"},
    {0x185, 0, 11, 0x12, "Trading Post"},
    {0x188, 2, 11, 0x14, "East of Sand Temple"},
    {0x188, 2, 12, 0x15, "South of Sand Sanctuary"},
    {0x18A, 2, 13, 0x16, "East of Pirate Hideout"},
    {0x187, 2, 10, 0x13, "Ocean Temple"},
    {0x184, 2, 9, 0x12, "East of Ocean Sanctuary"},
};

Request g_request;
bool g_asked = false;
Answer g_answer = Answer::Waiting;

int realm_scene(int realm) {
    static const int first = [] {
        for (int i = 0; i < st::kSceneCount; i++)
            if (std::string_view(st::scene_name(i)) == "t_area0") return i;
        return -1;
    }();
    return first < 0 ? -1 : first + realm;
}
int realm_of(int scene) {
    const int r = scene - realm_scene(0);
    return r >= 0 && r < 4 ? r : -1;
}
}  // namespace

const Gate& gate(int id) { return kGateList[id >= 0 && id < kGates ? id : 0]; }

const char* realm_name(int realm) {
    static const char* const kNames[4] = {"Forest Realm", "Snow Realm", "Ocean Realm", "Fire Realm"};
    return realm >= 0 && realm < 4 ? kNames[realm] : "";
}

void ask(const Request& r) { g_request = r, g_asked = true, g_answer = Answer::Waiting; }
bool take(Request& r) {
    if (!g_asked) return false;
    g_asked = false, r = g_request;
    return true;
}
void answer(Answer a) { g_answer = a; }
Answer answered() { return g_answer; }
void drop() { g_asked = false; }

bool GateTravel::unlocked(int id) const {
    if (id < 0 || id >= kGates) return false;
    const st::showcase::Inventory inv = st::showcase::read(peek_);
    const int f = kGateList[id].flag;
    return inv.valid && inv.have_story && (inv.story[size_t(f >> 5)] >> (f & 31) & 1u);
}

bool GateTravel::on_the_rails() const {
    const uint32_t player = peek_(st::showcase::kPlayerStatePtr), train = player ? peek_(player + st::showcase::kPsTrain) : 0;
    return train && peek_(train + kTrainNow) == kTrainDriving && peek_(train + kTrainNext) == 0;
}

const char* GateTravel::WhyNot() const {
    if (!now_.driving) return "Available while driving the train.";
    if (realm_of(now_.scene) < 0 || !now_.free || !on_the_rails() || IsWarpInProgress()) return "Not available right now.";
    for (int i = 0; i < kGates; i++)
        if (unlocked(i)) return "";
    return "Open a Warp Gate with the train's whistle first.";
}

std::vector<ntr::FastTravelDestination> GateTravel::GetDestinations() const {
    std::vector<ntr::FastTravelDestination> all;
    for (int i = 0; i < kGates; i++)
        all.push_back({i, kGateList[i].name, realm_name(kGateList[i].realm), unlocked(i)});
    return all;
}

bool GateTravel::StartWarp(int dest_id) {
    if (!CanFastTravelNow() || !unlocked(dest_id)) return false;
    const int here = realm_of(now_.scene);
    Request r;
    for (const Gate& g : kGateList)
        if (g.realm == here) r.warp = g.warp;  // (any of this realm's: where it leads is put right by the hook)
    r.scene = realm_scene(kGateList[dest_id].realm), r.spawn = kGateList[dest_id].spawn;
    ask(r);
    id_ = dest_id, frames_ = 0, left_ = false, step_ = Step::Ask;
    std::fprintf(stderr, "fast travel: to %s, %s\n", kGateList[id_].name, realm_name(kGateList[id_].realm));
    return true;
}

void GateTravel::cancel() {
    drop();
    step_ = Step::Idle;
}

void GateTravel::TickFrame() {
    if (step_ == Step::Idle) return;
    frames_++;
    if (step_ == Step::Ask) {
        if (answered() == Answer::Taken) {
            step_ = Step::Leave, frames_ = 0;
        } else if (answered() == Answer::Refused || frames_ > kAskFrames) {
            std::fprintf(stderr, "fast travel: given up: the train takes no gate now\n");
            cancel();
        }
        return;
    }
    // Into the light, the realm loaded, out of the gate: over when the train is the player's again.
    if (!now_.driving || !now_.free) left_ = true;
    if (left_ && now_.driving && now_.free && now_.scene == realm_scene(kGateList[id_].realm)) {
        std::fprintf(stderr, "fast travel: arrived (%d frames)\n", frames_);
        cancel();
    } else if (frames_ > kLeaveFrames) {
        std::fprintf(stderr, "fast travel: given up: no arrival\n");
        cancel();
    }
}

}  // namespace st::travel
