// Native Save confirmation & supervised DS save-sequence state machine (both PH and ST).
// Pure header-only logic with no SDL or GL dependencies (tested in engine/tests/test_save_flow.cpp).
//
// Flow:
//   Idle --request()--> Confirm ("Save your adventure? [Save] [Cancel]")
//   Confirm --A/Enter/tap Save--> Running (queues the game's Save -> Yes TouchSeq and waits for on_save / settle)
//   Confirm --B/Esc/Start/tap Cancel--> Idle (safe no-op)
//   Running --on_save + settle frames--> Done ("Saved!" toast for kToastFrames)
//   Running --timeout / abort()--> Failed (toast shown briefly, then Idle)
//
// Guarantees 100% authentic DS save files: the game's own Save -> Yes UI performs the SRAM write.
#pragma once

#include <cstdint>

namespace ntr {

// Key bitmasks matching runtime.hpp's ntr::Key (kept decoupled so this header stays standalone).
struct SaveFlowKeys {
    static constexpr uint32_t kA = 1u << 0;
    static constexpr uint32_t kB = 1u << 1;
    static constexpr uint32_t kStart = 1u << 3;
    static constexpr uint32_t kRight = 1u << 4;
    static constexpr uint32_t kLeft = 1u << 5;
    static constexpr uint32_t kUp = 1u << 6;
    static constexpr uint32_t kDown = 1u << 7;
};

// DS touch coordinates for one game's native Save -> Yes sequence.
struct SaveTouchCoords {
    bool open_menu_first = false;  // true if the Menu bar is not open yet
    int menu_x = 0, menu_y = 0;    // Menu bar toggle button
    int menu_wait_frames = 24;     // frames for Menu bar slide-in
    int save_btn_x = 0, save_btn_y = 0;  // Save button on the Menu bar
    int yes_wait_frames = 45;      // frames for DS Save prompt to appear
    int yes_btn_x = 0, yes_btn_y = 0;    // "Yes" button on DS Save prompt
};

// Pure state machine for the native Save confirmation dialog and completion toast.
class SaveFlow {
public:
    enum class State : uint8_t {
        Idle = 0,
        Confirm,  // Native modal open: "Save your adventure? [Save] [Cancel]"
        Running,  // Supervised DS Save -> Yes TouchSeq running; waiting for save commit
        Done,     // "Saved!" toast displaying
        Failed,   // Timed out or aborted; brief notice displaying
    };

    struct In {
        uint32_t pressed = 0;       // DS key bits pressed this frame
        bool cancel = false;        // Escape / Android Back
        bool tap = false;           // Tap inside confirmation dialog (button index passed below)
        int tap_choice = -1;        // 0 = Save, 1 = Cancel, -1 = outside buttons
        bool seq_busy = false;      // true while TouchSeq is still playing
        bool save_observed = false; // true on frame when host on_save() fired
    };

    struct Out {
        bool start_seq = false;     // edge: host should queue the DS Save -> Yes TouchSeq now
        bool cancel_seq = false;    // edge: host should cancel the TouchSeq (abort/timeout)
        bool finished = false;      // edge: save completed cleanly
        bool failed = false;        // edge: save timed out or aborted
    };

    static constexpr int kDefaultTimeoutFrames = 480;  // ~8 s at 60 fps
    static constexpr int kSettleFrames = 30;           // ~0.5 s after on_save() fires
    static constexpr int kToastFrames = 120;           // ~2 s at 60 fps
    static constexpr int kFailToastFrames = 150;       // ~2.5 s at 60 fps

    // Open the confirmation dialog (from Idle, Done, or Failed).
    // Default choice is 0 (Save) so A confirms quickly, Left/Right toggles to Cancel.
    void request() {
        if (state_ == State::Confirm || state_ == State::Running) return;
        state_ = State::Confirm;
        choice_ = 0;
        timer_ = 0;
        save_seen_ = false;
        settle_ = 0;
    }

    // Force-cancel from any state (e.g., scene change, game reset, quit).
    Out abort() {
        Out out;
        if (state_ == State::Running) {
            out.cancel_seq = true;
            out.failed = true;
        }
        state_ = State::Idle;
        choice_ = 0;
        timer_ = 0;
        save_seen_ = false;
        settle_ = 0;
        return out;
    }

    // Advance one frame.
    Out step(const In& in) {
        Out out;
        switch (state_) {
            case State::Idle:
                return out;

            case State::Confirm:
                if (in.cancel || (in.pressed & (SaveFlowKeys::kB | SaveFlowKeys::kStart))) {
                    state_ = State::Idle;
                    return out;
                }
                if (in.pressed & (SaveFlowKeys::kLeft | SaveFlowKeys::kRight | SaveFlowKeys::kUp | SaveFlowKeys::kDown)) {
                    choice_ = choice_ == 0 ? 1 : 0;
                }
                if (in.tap && (in.tap_choice == 0 || in.tap_choice == 1)) {
                    choice_ = in.tap_choice;
                    if (choice_ == 0) {
                        state_ = State::Running;
                        timer_ = kDefaultTimeoutFrames;
                        save_seen_ = false;
                        settle_ = 0;
                        out.start_seq = true;
                    } else {
                        state_ = State::Idle;
                    }
                    return out;
                }
                if (in.pressed & SaveFlowKeys::kA) {
                    if (choice_ == 0) {
                        state_ = State::Running;
                        timer_ = kDefaultTimeoutFrames;
                        save_seen_ = false;
                        settle_ = 0;
                        out.start_seq = true;
                    } else {
                        state_ = State::Idle;
                    }
                    return out;
                }
                return out;

            case State::Running:
                if (in.cancel) {
                    state_ = State::Failed;
                    timer_ = kFailToastFrames;
                    out.cancel_seq = true;
                    out.failed = true;
                    return out;
                }
                if (in.save_observed) {
                    save_seen_ = true;
                    settle_ = kSettleFrames;
                }
                if (save_seen_ && !in.seq_busy) {
                    if (--settle_ <= 0) {
                        state_ = State::Done;
                        timer_ = kToastFrames;
                        out.finished = true;
                        return out;
                    }
                }
                if (--timer_ <= 0) {
                    state_ = State::Failed;
                    timer_ = kFailToastFrames;
                    out.cancel_seq = true;
                    out.failed = true;
                    return out;
                }
                return out;

            case State::Done:
            case State::Failed:
                if (--timer_ <= 0) state_ = State::Idle;
                return out;
        }
        return out;
    }

    State state() const { return state_; }
    bool active() const { return state_ == State::Confirm || state_ == State::Running; }
    bool dialog_open() const { return state_ == State::Confirm; }
    bool running() const { return state_ == State::Running; }
    bool toast_visible() const { return state_ == State::Done || state_ == State::Failed; }
    bool save_seen() const { return save_seen_; }
    int choice() const { return choice_; }  // 0 = Save, 1 = Cancel
    int timer() const { return timer_; }
    const char* toast_text() const {
        if (state_ == State::Done) return "Saved!";
        if (state_ == State::Failed) return "Save cancelled";
        return "";
    }

    void set_timeout_frames(int frames) {
        if (state_ == State::Running && frames > 0) timer_ = frames;
    }

private:
    State state_ = State::Idle;
    int choice_ = 0;
    int timer_ = 0;
    bool save_seen_ = false;
    int settle_ = 0;
};

}  // namespace ntr
