// Unit tests for ntr::Spi: SPICNT timing & bit10/IRQ, instant_tsc mode, FirmwareMem stream & CRC16,
// PowerMan registers & battery/power-off latch, TSC DS/DSi Bank3 & mic/retrigger, and mid-transfer savestate.
#include <array>
#include <cstdint>
#include <cstdio>
#include <vector>

#include "spi.hpp"

namespace {

int g_fails = 0;

#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                   \
            g_fails++;                                                                             \
        }                                                                                          \
    } while (0)

#define CHECK_EQ(a, b)                                                                             \
    do {                                                                                           \
        const auto _a = (a);                                                                       \
        const auto _b = (b);                                                                       \
        if (!(_a == _b)) {                                                                         \
            std::fprintf(stderr, "FAIL %s:%d: %s (0x%llx) != %s (0x%llx)\n", __FILE__, __LINE__,   \
                         #a, (unsigned long long)_a, #b, (unsigned long long)_b);                  \
            g_fails++;                                                                             \
        }                                                                                          \
    } while (0)

uint8_t xfer_byte(ntr::Spi& spi, uint8_t val, uint64_t ts, uint32_t expected_delay) {
    auto r = spi.write_data(val, ts);
    CHECK(r.started);
    CHECK_EQ(r.delay_cycles, expected_delay);
    CHECK(spi.busy());
    auto d = spi.transfer_done(r.done_timestamp);
    CHECK(!spi.busy());
    CHECK_EQ(d.irq_raised, spi.irq_enabled());
    return spi.read_data();
}

void test_cnt_timing_irq_and_guards() {
    ntr::Spi spi(false);
    // Disabled SPICNT -> write_data ignored, reads return 0.
    spi.write_cnt(0x0000);
    auto r0 = spi.write_data(0xAA, 100);
    CHECK(!r0.started);
    CHECK_EQ(spi.read_data(), 0u);

    // Verify kCntWriteMask (0xCF03): reserved bits cleared, clock speeds 0..3 give 64..512 cycles.
    spi.write_cnt(0xFFFF);
    CHECK_EQ(spi.cnt(), uint16_t(0xCF03u));

    const uint32_t expected_delays[4] = {64, 128, 256, 512};
    for (uint16_t spd = 0; spd < 4; spd++) {
        spi.write_cnt(uint16_t(0xC100u | spd));  // bit15 | bit14(IRQ) | dev=1 (FirmwareMem)
        CHECK_EQ(spi.cnt(), uint16_t(0xC100u | spd));
        auto r = spi.write_data(0x9F, 1000);
        CHECK(r.started);
        CHECK_EQ(r.delay_cycles, expected_delays[spd]);
        // Second write while busy is ignored; ReadData while busy returns 0.
        CHECK(!spi.write_data(0x00, 1010).started);
        CHECK_EQ(spi.read_data(), 0u);
        auto done = spi.transfer_done(1000 + r.delay_cycles);
        CHECK(done.irq_raised);
        CHECK(!spi.busy());
    }

    // Disabling SPICNT releases hold on selected device.
    spi.write_cnt(0x8901);  // enabled | hold | dev=1
    xfer_byte(spi, 0x05, 2000, 128);
    CHECK(spi.dev_hold(ntr::Spi::DevFirmwareMem));
    spi.write_cnt(0x0101);  // clear bit15
    CHECK(!spi.dev_hold(ntr::Spi::DevFirmwareMem));
}

void test_firmware_stream_and_crc16() {
    std::vector<uint8_t> fw(256 * 1024, 0xFF);
    fw[0x1234] = 0x5A;
    fw[0x1235] = 0xC3;
    fw[0x1236] = 0x7E;

    ntr::Spi spi(false);
    spi.set_firmware(fw.data(), fw.size());
    spi.write_cnt(0x8900);  // FirmwareMem + Hold CS

    CHECK_EQ(xfer_byte(spi, 0x03, 100, 64), 0u);     // READ
    CHECK_EQ(xfer_byte(spi, 0x00, 200, 64), 0u);     // addr hi
    CHECK_EQ(xfer_byte(spi, 0x12, 300, 64), 0u);     // addr mid
    CHECK_EQ(xfer_byte(spi, 0x34, 400, 64), 0u);     // addr lo
    CHECK_EQ(xfer_byte(spi, 0x00, 500, 64), 0x5Au);  // byte 0
    CHECK_EQ(xfer_byte(spi, 0x00, 600, 64), 0xC3u);  // byte 1
    // Final byte without Hold releases chipselect.
    spi.write_cnt(0x8100);
    CHECK_EQ(xfer_byte(spi, 0x00, 700, 64), 0x7Eu);
    CHECK(!spi.dev_hold(ntr::Spi::DevFirmwareMem));

    // Standard CRC-16/MODBUS ("123456789" -> 0x4B37 when starting from 0xFFFF).
    const uint8_t msg[] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
    CHECK_EQ(ntr::Spi::crc16(msg, sizeof(msg), 0xFFFF), 0x4B37u);
}

void test_powerman_battery_and_poweroff() {
    ntr::Spi spi(false);
    spi.write_cnt(0x8800);  // PowerMan + Hold

    // Read reg 1 (battery status) before and after low battery flag.
    CHECK_EQ(xfer_byte(spi, 0x81, 100, 64), 0u);
    CHECK_EQ(xfer_byte(spi, 0x00, 200, 64), 0x00u);  // battery okay -> bit0=0
    spi.write_cnt(0x0000);                           // drop Enable (releases CS)
    spi.write_cnt(0x8800);                           // PowerMan + Hold
    spi.set_battery_level_okay(false);
    xfer_byte(spi, 0x81, 300, 64);
    CHECK_EQ(xfer_byte(spi, 0x00, 400, 64), 0x01u);  // battery low -> bit0=1

    // Write reg 0 with bit6 (0x40): release CS first so next byte is new command!
    spi.write_cnt(0x0000);
    spi.write_cnt(0x8800);
    xfer_byte(spi, 0x00, 500, 64);
    xfer_byte(spi, 0x40, 600, 64);
    CHECK(spi.consume_power_off_requested());
    CHECK(!spi.consume_power_off_requested());
}

void test_tsc_ds_mic_instant_and_dsi_bank3() {
    ntr::Spi spi(false);
    // Screen pixel coords (0x12, 0x45) scale internally to (0x0120, 0x0450).
    spi.set_touch_coords(0x12, 0x45);
    spi.set_instant_tsc(true);

    spi.write_cnt(0x8A00);  // TSC + Hold

    // instant_tsc returns 0-cycle delay for TSC transfers, while FirmwareMem/PowerMan remain timed.
    CHECK_EQ(xfer_byte(spi, 0x90, 100, 0), 0u);      // 12-bit TouchY (0x0450)
    CHECK_EQ(xfer_byte(spi, 0x00, 150, 0), 0x22u);   // (0x0450 >> 5) & 0x7F = 0x22
    CHECK_EQ(xfer_byte(spi, 0xD0, 200, 0), 0x80u);   // (0x0450 << 3) & 0xFF = 0x80, AND retriggers TouchX (0x0120)!
    CHECK_EQ(xfer_byte(spi, 0x00, 250, 0), 0x09u);   // (0x0120 >> 5) & 0x7F = 0x09
    CHECK_EQ(xfer_byte(spi, 0x00, 300, 0), 0x00u);   // (0x0120 << 3) & 0xFF = 0x00

    // Mic channel 0x60: signed s16 ^ 0x8000 >> 4 -> e.g. 0x1230 ^ 0x8000 = 0x9230 -> 0x0923.
    spi.set_last_mic_sample(0x1230);
    xfer_byte(spi, 0xE0, 400, 0);                    // control_byte=0xE0 -> channel 0x60
    const uint8_t hi = xfer_byte(spi, 0x00, 500, 0);
    const uint8_t lo = xfer_byte(spi, 0x00, 600, 0);
    CHECK_EQ(uint16_t((hi << 8) | lo) >> 3, 0x0923u);

    // DSi TSC Bank 3 read/write (note DSi SPI drops CS between index/value pairs if desired, or uses 2-byte frames).
    ntr::Spi dsi(true);
    auto fw = dsi.fw();
    auto pm = dsi.pm();
    auto tsc = dsi.tsc();
    tsc.tsc_mode = 0x01;
    tsc.bank = 3;
    tsc.bank3_regs[0x05] = 0xA9;
    dsi.load_state(0x8A00, fw, pm, tsc);
    CHECK_EQ(xfer_byte(dsi, (0x05u << 1) | 1u, 300, 64), 0u);  // index: read register 5 of bank 3
    CHECK_EQ(xfer_byte(dsi, 0x00, 400, 64), 0xA9u);            // data: returns 0xA9
}

void test_savestate_roundtrip() {
    ntr::Spi a(false);
    a.set_touch_coords(0x32, 0x65);
    a.write_cnt(0xC901);  // IRQ | Hold | Dev=1 (FirmwareMem) | Speed=1 (128 cycles)
    CHECK_EQ(xfer_byte(a, 0x9F, 4000, 128), 0u);  // cmd 0x9F (JEDEC ID)
    auto r = a.write_data(0x00, 5000);            // mid-transfer read of JEDEC ID byte 1 (0x20)
    CHECK(r.started);

    ntr::Spi b(false);
    b.load_state(a.cnt(), a.fw(), a.pm(), a.tsc());
    auto done = b.transfer_done(r.done_timestamp);
    CHECK(done.irq_raised);
    CHECK(!b.busy());
    CHECK_EQ(b.read_data(), 0x20u);
}

}  // namespace

int main() {
    test_cnt_timing_irq_and_guards();
    test_firmware_stream_and_crc16();
    test_powerman_battery_and_poweroff();
    test_tsc_ds_mic_instant_and_dsi_bank3();
    test_savestate_roundtrip();
    if (g_fails) {
        std::fprintf(stderr, "test_spi: %d FAILURES\n", g_fails);
        return 1;
    }
    std::fprintf(stderr, "test_spi: all tests passed\n");
    return 0;
}
