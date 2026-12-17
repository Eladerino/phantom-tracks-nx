// The picker's music, apart from the console: which file each game's music is, making it from the ROM (title_music.hpp),
// and playing the chosen game's with fades and its loop. main.cpp runs it on two threads.
#pragma once

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "gateway.hpp"
#include "launcher_ux.hpp"
#include "title_music.hpp"

namespace gateway {

inline constexpr int kOutputRate = 48000;

// The ROM's tracks to choose from, by their numbers in its sound archive, the title theme first.
const std::vector<int>& tracks(int game);
// <card>/switch/phantom-tracks/music/<game>.wav: the track last made
std::filesystem::path music_file(const Places& at, const Game& g);
// Makes that file from track `number` when it is not there, or is another track, from another ROM or an older version of the player. false with `error`
// when it cannot; what was there before is then gone or untouched, never half written.
bool make_music(const Places& at, const Game& g, int number, const std::filesystem::path& rom, const Progress& progress,
                std::string& error);
// A song whose loop is only a short tail (Spirit Tracks: seven seconds after a minute) would stay on it for good: it
// fades out there instead and starts again. Then every song is brought to about the same loudness.
void finish_song(Song& song);

// Plays one file at a time. choose() from any thread; fill() from the sound thread.
class Jukebox {
public:
    void choose(const std::filesystem::path& file);  // "" for none. The one playing fades out first
    void fill(int16_t* out, size_t frames);          // kOutputRate, stereo
    bool silent() const { return silent_; }          // nothing playing, and nothing to play
    void volume(float v) { volume_ = v; }            // 0..1
    bool uses(const std::filesystem::path& file);    // it is open, or about to be: not to be written
    OneShots& shots() { return shots_; }             // short sounds over the music (launcher_ux.hpp)

private:
    struct Close {
        void operator()(std::FILE* f) const { std::fclose(f); }
    };
    bool open(const std::filesystem::path& file);
    bool next(int16_t (&frame)[2]);  // the file's next frame, round its loop; false when it cannot be read

    OneShots shots_;
    std::mutex lock_;
    std::filesystem::path wanted_, opening_, open_;
    std::atomic<float> volume_{1};
    std::atomic<bool> silent_{true};
    // (the sound thread's own)
    std::filesystem::path playing_;
    std::unique_ptr<std::FILE, Close> file_;
    WavInfo info_;
    std::vector<int16_t> block_;
    size_t block_at_ = 0;
    uint32_t file_at_ = 0;
    int16_t before_[2] = {}, after_[2] = {};
    uint32_t phase_ = 0;  // between the two, in 1/kOutputRate
    float gain_ = 0, loud_ = 1;
};

}  // namespace gateway
