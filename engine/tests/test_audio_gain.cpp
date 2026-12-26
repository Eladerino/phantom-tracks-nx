#undef NDEBUG  // (a Release test must still run the assertions)
#include <cassert>
#include <cstdint>

#include "audio_gain.hpp"

namespace {

struct FakeAudioRam {
    std::uint32_t ex_track = 0x037FD614u + 2u * 0x40u;
    std::uint32_t player_status = 0x00010003u;
    std::uint32_t player_tracks = 0xFFFFFFFFu & 0xFFFFFF02u;
    std::uint32_t player_bank = 0x02123400u;
    std::uint32_t track_seq = 0x02120010u;
};

std::uint32_t read_fake_ram(void* ctx, std::uint32_t addr, bool* ok) {
    const auto* ram = static_cast<const FakeAudioRam*>(ctx);
    *ok = true;
    if (addr == 0x037FCE5Cu + 5u * 0x54u + 0x30u) return ram->ex_track;
    if (addr == 0x037FD3D4u) return ram->player_status;
    if (addr == 0x037FD3D4u + 0x08u) return 0xFFFFFF02u;
    if (addr == 0x037FD3D4u + 0x0Cu) return 0xFFFFFFFFu;
    if (addr == 0x037FD3D4u + 0x10u) return 0xFFFFFFFFu;
    if (addr == 0x037FD3D4u + 0x14u) return 0xFFFFFFFFu;
    if (addr == 0x037FD3D4u + 0x20u) return ram->player_bank;
    if (addr == (0x037FD614u + 2u * 0x40u) + 0x28u) return ram->track_seq;
    *ok = false;
    return 0;
}

}  // namespace

int main() {
    // Scaling helper preserves sample at 100% and scales cleanly downward.
    assert(ntr::scale_audio_sample(12345, 65536u) == 12345);
    assert(ntr::scale_audio_sample(-10000, 32768u) == -5000);
    assert(ntr::scale_audio_sample(10000, 0u) == 0);

    // Gain ramp transitions smoothly over kRampTicks.
    ntr::AudioGainRamp ramp;
    assert(ramp.current_q16() == 65536u);
    ramp.set_target(50);
    std::uint32_t mid = 0;
    for (int i = 0; i < ntr::AudioGainRamp::kRampTicks / 2; ++i) mid = ramp.advance();
    assert(mid > 32768u && mid < 65536u);
    for (int i = ntr::AudioGainRamp::kRampTicks / 2; i < ntr::AudioGainRamp::kRampTicks + 5; ++i) ramp.advance();
    assert(ramp.current_q16() == 50u * 65536u / 100u);

    // Snapshot & restore keep ramp state exact.
    const auto snap = ramp.snapshot();
    ramp.set_target(0);
    ramp.advance();
    ramp.restore(snap.current, snap.target, snap.from, snap.position);
    assert(ramp.current_q16() == snap.current && ramp.target_q16() == snap.target);

    // Controller neutral default leaves per-channel scaling disabled and master at 65536.
    ntr::AudioGainController ctrl;
    std::uint32_t master_q16 = 0;
    bool per_channel = true;
    std::uint32_t ch_q16[16]{};
    ctrl.tick(master_q16, per_channel, ch_q16);
    assert(master_q16 == 65536u && !per_channel);

    // Parameterized Nitro owner lookup + source group classification.
    FakeAudioRam fake;
    ntr::SoundMemoryLayout layout;
    layout.ex_channels_addr = 0x037FCE5Cu;
    layout.players_addr = 0x037FD3D4u;
    layout.tracks_addr = 0x037FD614u;
    layout.bgm_bank = 0x02123400u;
    layout.sfx_bank = 0x02129000u;
    ctrl.set_layout(layout, &read_fake_ram, &fake);
    ctrl.on_key_on(5, 0x02201000u);
    assert(ctrl.channel_group(5) == ntr::SoundGroup::Music);

    ctrl.set_gains(100, 50, 100);
    for (int i = 0; i < ntr::AudioGainRamp::kRampTicks + 2; ++i) ctrl.tick(master_q16, per_channel, ch_q16);
    assert(master_q16 == 65536u && per_channel);
    assert(ch_q16[5] == 50u * 65536u / 100u);
    assert(ch_q16[0] == 65536u);
    return 0;
}
