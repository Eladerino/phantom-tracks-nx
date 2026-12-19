#include "jukebox.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <system_error>

namespace fs = std::filesystem;

namespace gateway {
namespace {

// Numbers in each game's sound archive. First the title theme: what the title's own scene plays (the first of the games'
// event files: demo00, d00_01). Then the others that loop and are longer than half a minute, each tune once.
const std::vector<int> kTracks[2] =
    {{1, 9, 11, 13, 14, 20, 22, 27, 30, 31, 32, 34, 36, 37, 39, 48, 50, 52, 63, 71, 77, 78, 79, 88, 101,
     102, 103, 105, 106, 107, 110, 167, 174, 178, 197, 204, 205, 206, 208, 209, 212, 213, 223, 225, 233},
     {160, 3, 6, 10, 11, 12, 13, 15, 16, 17, 18, 19, 21, 22, 23, 24, 27, 29, 31, 33, 35, 37, 39, 41, 42, 44,
     46, 48, 50, 52, 55, 56, 58, 59, 61, 64, 65, 66, 70, 74, 76, 77, 79, 80, 81, 82, 83, 84, 85, 87, 88, 89,
     90, 91, 92, 93, 94, 95, 96, 98, 99, 164, 181, 193, 230, 256, 258, 262, 272, 277, 278, 289, 351, 352,
     353}};
constexpr int kVersion = 1;  // of the player and of finish_song: another one makes the files again

// Which ROM a file was made from: its header, up to the header's own checksum.
std::string tag_of(const fs::path& rom, int number) {
    const std::unique_ptr<std::FILE, int (*)(std::FILE*)> f(std::fopen(rom.string().c_str(), "rb"), std::fclose);
    unsigned char h[0x160];
    if (!f || std::fread(h, 1, sizeof h, f.get()) != sizeof h) return {};
    uint64_t sum = 0xCBF29CE484222325ull;
    for (const unsigned char c : h) sum = (sum ^ c) * 0x100000001B3ull;
    char text[64];
    std::snprintf(text, sizeof text, "phantom-tracks %04d %04d %016llx", kVersion, number, static_cast<unsigned long long>(sum));
    return text;
}

}  // namespace

const std::vector<int>& tracks(int game) { return kTracks[game]; }

fs::path music_file(const Places& at, const Game& g) { return at.home() / "music" / (std::string(g.id) + ".wav"); }

bool make_music(const Places& at, const Game& g, int number, const fs::path& rom, const Progress& progress, std::string& error) {
    const std::string tag = tag_of(rom, number);
    if (tag.empty()) return error = "the ROM cannot be read", false;
    const fs::path file = music_file(at, g);
    if (WavInfo info; read_wav(file, info) && info.tag == tag) return true;
    Song song;
    if (!render_sequence(rom, number, song, error, progress)) return false;
    finish_song(song);
    return write_wav(file, song, tag, error);
}

void finish_song(Song& song) {
    const size_t n = song.frames(), fade = std::min(n, size_t(kMusicRate) * 4);
    if (song.loop_start > size_t(kMusicRate) * 20 && n - song.loop_start < size_t(kMusicRate) * 20) {
        for (size_t i = n - fade; i < n; i++)
            for (size_t c = 0; c < 2; c++) song.samples[i * 2 + c] = int16_t(song.samples[i * 2 + c] * double(n - i) / double(fade));
        song.samples.resize(song.samples.size() + size_t(kMusicRate) * 2);  // (a second of nothing before it starts again)
        song.loop_start = 0;
    }
    double power = 0;
    int peak = 1;
    for (const int16_t s : song.samples) power += double(s) * s, peak = std::max(peak, std::abs(int(s)));
    const double loud = std::sqrt(power / double(std::max<size_t>(song.samples.size(), 1)));
    if (loud < 1) return;
    const double gain = std::min({2600 / loud, 26000.0 / peak, 8.0});
    for (int16_t& s : song.samples) s = int16_t(std::lround(s * gain));
}

void Jukebox::choose(const fs::path& file) {
    const std::lock_guard hold(lock_);
    wanted_ = file;
    if (!file.empty()) silent_ = false;
}

bool Jukebox::uses(const fs::path& file) {
    const std::lock_guard hold(lock_);
    return wanted_ == file || opening_ == file || open_ == file;
}

bool Jukebox::open(const fs::path& file) {
    file_.reset();
    if (!read_wav(file, info_)) return false;
    file_.reset(std::fopen(file.string().c_str(), "rb"));
    if (!file_ || std::fseek(file_.get(), info_.data, SEEK_SET) != 0) return file_.reset(), false;
    block_.clear(), block_at_ = 0, file_at_ = 0, phase_ = 0, gain_ = 0;
    return next(before_) && next(after_);
}

bool Jukebox::next(int16_t (&frame)[2]) {
    if (block_at_ >= block_.size()) {
        if (file_at_ >= info_.frames) {
            file_at_ = info_.loop_start;
            if (std::fseek(file_.get(), info_.data + long(file_at_) * 2 * info_.channels, SEEK_SET) != 0) return false;
        }
        const size_t n = std::min<size_t>(4096, info_.frames - file_at_);
        block_.resize(n * info_.channels), block_at_ = 0;
        if (std::fread(block_.data(), size_t(info_.channels) * 2, n, file_.get()) != n) return block_.clear(), false;
        file_at_ += uint32_t(n);
    }
    frame[0] = block_[block_at_], frame[1] = block_[block_at_ + info_.channels - 1];
    block_at_ += info_.channels;
    return true;
}

void Jukebox::fill(int16_t* out, size_t frames) {
    fs::path wanted;
    {
        const std::lock_guard hold(lock_);
        wanted = opening_ = wanted_;
    }
    constexpr float kIn = 1.f / (0.6f * kOutputRate), kOut = 1.f / (0.25f * kOutputRate);
    const float loud = volume_;
    for (size_t i = 0; i < frames; i++) {
        loud_ += std::clamp(loud - loud_, -kIn, kIn);  // (no click)
        if (playing_ != wanted && gain_ <= 0) {  // (a file that cannot be read is not tried again until chosen anew)
            playing_ = wanted;
            if (playing_.empty() || !open(playing_)) file_.reset();
        }
        if (!file_) {
            out[i * 2] = out[i * 2 + 1] = 0, gain_ = 0;
            continue;
        }
        gain_ = playing_ == wanted ? std::min(1.f, gain_ + kIn) : std::max(0.f, gain_ - kOut);
        const float part = float(phase_) / kOutputRate;
        for (size_t c = 0; c < 2; c++)
            out[i * 2 + c] = int16_t((float(before_[c]) + float(after_[c] - before_[c]) * part) * gain_ * loud_);
        for (phase_ += info_.rate; phase_ >= kOutputRate; phase_ -= kOutputRate) {
            before_[0] = after_[0], before_[1] = after_[1];
            if (!next(after_)) {
                file_.reset();
                break;
            }
        }
    }
    shots_.mix(out, frames, kOutputRate, loud_);
    const std::lock_guard hold(lock_);
    open_ = file_ ? playing_ : fs::path();
    silent_ = wanted_.empty() && !file_ && !shots_.active();
}

}  // namespace gateway
