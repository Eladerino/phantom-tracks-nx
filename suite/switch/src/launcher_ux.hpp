// Launcher UX, apart from the console: one-shot sounds over the music, the
// first-launch intro clock, and the continue picture reader. Nothing here
// holds game data: sounds are rendered in memory from the player's own ROM
// (title_music.hpp) and the picture is the player's own resume file.
#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string>
#include <vector>

#include "canvas.hpp"

namespace gateway {

// Where a short sound is in a game's sound archive: sequence archive, entry.
// The puzzle entry was identified by its exact eight-note shape in both
// games (the same entry number in each); it has not been heard by the code's
// author, so a hands-on check is still owed. The navigation candidate is a
// high, short chime shape in Phantom Hourglass and is NOT proven to be the
// fairy: it only plays in the explicit "try the fairy" setting, never by
// default, until somebody hears it and says so.
struct SoundId {
    int archive, entry;
};
inline constexpr SoundId kPuzzleSound{0, 1};
inline constexpr SoundId kNavCandidate{0, 29};  // 0.17 s high chime; entry 30 was rejected (3.7 s, 127 notes)  // Phantom Hourglass only, provisional

// Short in-memory sounds mixed over the launcher music. One voice: a new
// sound replaces the old tail instead of piling up, the same sound again
// inside the coalesce window is dropped (held-direction repeat), and mute
// cuts a playing tail at once. Buffers are kMusicRate stereo; mix() is the
// output rate. No disk cache: nothing extracted is ever written down.
class OneShots {
public:
    static constexpr int kSlots = 4;  // game * 2 + (0 puzzle, 1 navigation)
    void set(int slot, std::vector<int16_t> samples);
    bool have(int slot) const;
    // false when there is no such sound (no ROM, or it could not be made:
    // silence, never an error) or the repeat was coalesced.
    bool trigger(int slot, float gain, uint64_t now_ms);
    void mute();  // cuts the playing tail now
    bool active() const;
    void mix(int16_t* out, size_t frames, int output_rate, float volume);

private:
    mutable std::mutex lock_;
    std::array<std::vector<int16_t>, kSlots> buffers_;
    int slot_ = -1;
    double at_ = 0;  // frames into the buffer
    float gain_ = 0;
    uint64_t last_ms_ = 0;
    int last_slot_ = -1;
};

// The intro's clock (Two Moons, provisional pick). First launch only is the
// caller's splash_seen; this owns the timing rules: a button held from the
// launch is not a skip (input counts only after everything was released),
// any button or tap after that skips with a short fade, and reduced motion
// is the final picture fading in and out. Music is never touched here.
struct SplashClock {
    static constexpr double kDuration = 2.4, kFade = 0.15;
    bool fade_only = false;
    double t = 0;
    bool released = false;
    double skip_at = -1;
    // One frame. `held` is any button or finger down. True when finished.
    bool step(double seconds, bool held);
    double end() const { return skip_at >= 0 ? skip_at + kFade : kDuration; }
    float fade_out() const;  // 0 shown, 1 gone
    double shown_t() const { return fade_only ? kDuration : t; }
};

// The continue picture: the engine's own uncompressed RGB PNG. `bottom_half`
// for resume.png (both screens stacked); a high-quality bottom-screen file
// is read whole. Blank, near-uniform, corrupt or wrong-format files are
// false, so the launcher keeps its drawn scene. No error is shown for it.
bool load_continue_picture(const std::filesystem::path& path, bool bottom_half, Picture& out);
// The picture for a game, only while its resume state is there and about as
// new as the picture (a stale picture must not promise a Continue).
bool continue_picture(const std::filesystem::path& states, Picture& out);

}  // namespace gateway
