// Host-only audio channel classification and gain ramp (Nintendo DS SPU, never alters guest state or capture).
#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <unordered_map>

namespace ntr {

enum class SoundGroup : std::uint8_t { Unknown, Music, SoundEffects, LowHealthBeep };

struct SoundMemoryLayout {
    std::uint32_t ex_channels_addr = 0;  // ARM7/main-RAM array of SNDExChannel structs (0: unmapped)
    std::uint32_t players_addr = 0;      // ARM7/main-RAM array of SNDPlayer structs
    std::uint32_t tracks_addr = 0;       // ARM7/main-RAM array of SNDTrack structs
    std::uint32_t ex_stride = 0x54u;
    std::uint32_t player_stride = 0x24u;
    std::uint32_t track_stride = 0x40u;
    std::uint32_t ex_track_ptr_offset = 0x30u;
    std::uint32_t bgm_bank = 0;
    std::uint32_t sfx_bank = 0;
    bool valid() const { return ex_channels_addr != 0 && players_addr != 0 && tracks_addr != 0; }
};

struct SoundOwner {
    int player = -1;
    int track = -1;
    std::uint32_t bank = 0;
    std::uint32_t track_ptr = 0;
    std::uint32_t current_sequence = 0;
};

using SoundMemoryRead = std::uint32_t (*)(void* context, std::uint32_t address, bool* ok);

inline SoundOwner resolve_sound_owner(SoundMemoryRead read, void* context, const SoundMemoryLayout& layout,
                                        unsigned channel) {
    if (!read || !layout.valid() || channel >= 16) return {};
    bool ok = false;
    const std::uint32_t track_ptr =
        read(context, layout.ex_channels_addr + channel * layout.ex_stride + layout.ex_track_ptr_offset, &ok);
    if (!ok) return {};
    if (track_ptr < layout.tracks_addr || track_ptr >= layout.tracks_addr + 32u * layout.track_stride ||
        (track_ptr - layout.tracks_addr) % layout.track_stride != 0)
        return {-1, -1, 0, track_ptr};
    const int track = static_cast<int>((track_ptr - layout.tracks_addr) / layout.track_stride);
    for (int slot = 0; slot < 16; ++slot) {
        const std::uint32_t base = layout.players_addr + std::uint32_t(slot) * layout.player_stride;
        const std::uint32_t status_no = read(context, base, &ok);
        if (!ok || (status_no & 0xffu) != 3u) continue;
        for (int word = 0; word < 4; ++word) {
            const std::uint32_t tracks = read(context, base + 0x08u + std::uint32_t(word * 4), &ok);
            if (!ok) break;
            for (int byte = 0; byte < 4; ++byte) {
                if (((tracks >> (byte * 8)) & 0xffu) != std::uint32_t(track)) continue;
                const auto bank = read(context, base + 0x20u, &ok);
                if (!ok || bank < 0x02000000u || bank >= 0x03000000u || (bank & 3)) return {};
                const auto sequence = read(context, track_ptr + 0x28u, &ok);
                return {static_cast<int>((status_no >> 8) & 0xffu), track, bank, track_ptr, ok ? sequence : 0};
            }
        }
    }
    return {-1, track, 0, track_ptr};
}

inline SoundGroup classify_sound_group(int player, std::uint32_t bank, std::uint32_t bgm_bank,
                                       std::uint32_t sfx_bank) {
    (void)player;
    if (bank && bgm_bank && bank == bgm_bank) return SoundGroup::Music;
    if (bank && sfx_bank && bank == sfx_bank) return SoundGroup::SoundEffects;
    return SoundGroup::Unknown;
}

class SoundSourceGroups {
public:
    void observe(std::uint32_t source, SoundGroup group) {
        if (!source || group == SoundGroup::Unknown) return;
        if (groups_.size() >= 1024 && !contains(source)) return;
        auto [it, inserted] = groups_.emplace(source, group);
        if (!inserted && it->second != group) it->second = SoundGroup::Unknown;
    }
    SoundGroup find(std::uint32_t source) const {
        const auto it = groups_.find(source);
        return it == groups_.end() ? SoundGroup::Unknown : it->second;
    }
    bool contains(std::uint32_t source) const { return groups_.find(source) != groups_.end(); }
    void clear() { groups_.clear(); }

private:
    std::unordered_map<std::uint32_t, SoundGroup> groups_;
};

inline std::int32_t scale_audio_sample(std::int32_t sample, std::uint32_t gain_q16) {
    if (gain_q16 == 65536u) return sample;
    return static_cast<std::int32_t>((static_cast<std::int64_t>(sample) * gain_q16) / 65536);
}

class AudioGainRamp {
public:
    static constexpr int kRampTicks = 328;  // ~10 ms at the DS 32.768 kHz SPU mix rate
    struct Snapshot { std::uint32_t current, target, from; int position; };

    void set_target(int percent) {
        const std::uint32_t next = static_cast<std::uint32_t>(std::clamp(percent, 0, 100)) * 65536u / 100u;
        if (next == target_q16_) return;
        from_q16_ = current_q16_;
        target_q16_ = next;
        position_ = 0;
    }

    std::uint32_t advance() {
        if (position_ < kRampTicks) {
            ++position_;
            const std::int64_t delta = static_cast<std::int64_t>(target_q16_) - from_q16_;
            current_q16_ = static_cast<std::uint32_t>(static_cast<std::int64_t>(from_q16_) +
                                                       delta * position_ / kRampTicks);
        }
        return current_q16_;
    }

    std::uint32_t current_q16() const { return current_q16_; }
    std::uint32_t target_q16() const { return target_q16_; }
    std::uint32_t from_q16() const { return from_q16_; }
    int position() const { return position_; }
    Snapshot snapshot() const { return {current_q16_, target_q16_, from_q16_, position_}; }
    void restore(std::uint32_t current, std::uint32_t target, std::uint32_t from, int position) {
        current_q16_ = current;
        target_q16_ = target;
        from_q16_ = from;
        position_ = std::clamp(position, 0, kRampTicks);
    }

private:
    std::uint32_t current_q16_ = 65536u, target_q16_ = 65536u, from_q16_ = 65536u;
    int position_ = kRampTicks;
};

inline std::uint32_t combined_audio_gain(std::uint32_t a_q16, std::uint32_t b_q16) {
    return static_cast<std::uint32_t>((std::uint64_t(a_q16) * b_q16) / 65536u);
}

using ChannelClassifier = SoundGroup (*)(void* context, int channel, std::uint32_t src_addr);

// Thread-safe controller bridging UI slider changes (0..100%) to click-free SPU mix ramps.
class AudioGainController {
public:
    void set_gains(int master_percent, int music_percent = 100, int sfx_percent = 100) {
        target_master_.store(std::clamp(master_percent, 0, 100), std::memory_order_relaxed);
        target_music_.store(std::clamp(music_percent, 0, 100), std::memory_order_relaxed);
        target_sfx_.store(std::clamp(sfx_percent, 0, 100), std::memory_order_relaxed);
    }

    void set_classifier(ChannelClassifier fn, void* context = nullptr) {
        classifier_ = fn;
        classifier_ctx_ = context;
    }

    void on_key_on(int channel, std::uint32_t src_addr) {
        if (channel < 0 || channel >= 16) return;
        SoundGroup group = SoundGroup::Unknown;
        if (classifier_) group = classifier_(classifier_ctx_, channel, src_addr);
        else if (layout_.valid() && mem_read_) {
            const SoundOwner owner = resolve_sound_owner(mem_read_, mem_ctx_, layout_, unsigned(channel));
            group = classify_sound_group(owner.player, owner.bank, layout_.bgm_bank, layout_.sfx_bank);
            if (group != SoundGroup::Unknown) source_groups_.observe(src_addr, group);
            else group = source_groups_.find(src_addr);
        }
        channel_groups_[size_t(channel)] = group;
        channel_gains_q16_[size_t(channel)] = gain_for_group(group);
    }

    void set_layout(const SoundMemoryLayout& layout, SoundMemoryRead read, void* context) {
        layout_ = layout;
        mem_read_ = read;
        mem_ctx_ = context;
    }

    void tick(std::uint32_t& out_master_q16, bool& out_per_channel, std::uint32_t out_channel_q16[16]) {
        master_ramp_.set_target(target_master_.load(std::memory_order_relaxed));
        music_ramp_.set_target(target_music_.load(std::memory_order_relaxed));
        sfx_ramp_.set_target(target_sfx_.load(std::memory_order_relaxed));

        out_master_q16 = master_ramp_.advance();
        const std::uint32_t music_q16 = music_ramp_.advance();
        const std::uint32_t sfx_q16 = sfx_ramp_.advance();
        out_per_channel = (music_q16 != 65536u || sfx_q16 != 65536u);
        if (!out_per_channel) return;
        for (int ch = 0; ch < 16; ++ch) {
            const std::uint32_t g = gain_for_group(channel_groups_[size_t(ch)]);
            channel_gains_q16_[size_t(ch)] = g;
            out_channel_q16[ch] = g;
        }
    }

    std::uint32_t master_q16() const { return master_ramp_.current_q16(); }
    std::uint32_t music_q16() const { return music_ramp_.current_q16(); }
    std::uint32_t sfx_q16() const { return sfx_ramp_.current_q16(); }
    SoundGroup channel_group(int ch) const {
        return (ch >= 0 && ch < 16) ? channel_groups_[size_t(ch)] : SoundGroup::Unknown;
    }

private:
    std::uint32_t gain_for_group(SoundGroup group) const {
        switch (group) {
            case SoundGroup::Music: return music_ramp_.current_q16();
            case SoundGroup::SoundEffects:
            case SoundGroup::LowHealthBeep: return sfx_ramp_.current_q16();
            default: return 65536u;
        }
    }

    std::atomic<int> target_master_{100}, target_music_{100}, target_sfx_{100};
    AudioGainRamp master_ramp_, music_ramp_, sfx_ramp_;
    std::array<SoundGroup, 16> channel_groups_{};
    std::array<std::uint32_t, 16> channel_gains_q16_{
        65536u, 65536u, 65536u, 65536u, 65536u, 65536u, 65536u, 65536u,
        65536u, 65536u, 65536u, 65536u, 65536u, 65536u, 65536u, 65536u};
    ChannelClassifier classifier_ = nullptr;
    void* classifier_ctx_ = nullptr;
    SoundMemoryLayout layout_{};
    SoundMemoryRead mem_read_ = nullptr;
    void* mem_ctx_ = nullptr;
    SoundSourceGroups source_groups_;
};

}  // namespace ntr
