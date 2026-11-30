#include "check.h"
#include "core/fusion2_gpu.h"

using namespace rl;
using namespace rl::fusion2gpu;

static LightState make(Effect e, Rgb c, int pct, bool on = true) {
    LightState s;
    s.on = on;
    s.effect = e;
    s.color = c;
    s.brightness = pct;
    return s;
}

static void checkBankGroup(const std::vector<Packet>& packets, size_t first, uint8_t base,
                           uint8_t mode, Rgb c) {
    for (size_t i = 0; i < 4; ++i) {
        CHECK((packets[first + i] == Packet{(uint8_t)(base + i), mode, c.r, c.g, c.b, c.r, c.g, c.b}));
    }
}

TEST(fusion2gpu_static_packets_match_gcc_simple18) {
    const auto packets = packetsFor(make(Effect::Static, Rgb{1, 2, 3}, 100));
    CHECK_EQ(packets.size(), 15u);  // mode for areas 1/4/5, then four color-bank writes per area

    CHECK((packets[0] == Packet{0x88, 1, 2, 0x63, 0, 1, 0, 0}));
    CHECK((packets[1] == Packet{0x88, 1, 2, 0x63, 0, 4, 0, 0}));
    CHECK((packets[2] == Packet{0x88, 1, 2, 0x63, 0, 5, 0, 0}));

    checkBankGroup(packets, 3, 0xB0, 1, Rgb{1, 2, 3});   // area 1
    checkBankGroup(packets, 7, 0xBC, 1, Rgb{1, 2, 3});   // area 4
    checkBankGroup(packets, 11, 0xC0, 1, Rgb{1, 2, 3});  // area 5
    for (const Packet& p : packets) CHECK(!isPersistent(p));
}

TEST(fusion2gpu_off_and_effects_match_gcc_simple18) {
    const auto off = packetsFor(make(Effect::Static, Rgb{255, 255, 255}, 100, false));
    CHECK_EQ(off.size(), 15u);
    CHECK_EQ(off[0][3], 0);
    CHECK((off[3] == Packet{0xB0, 1, 0, 0, 0, 0, 0, 0}));

    const auto breathing = packetsFor(make(Effect::Breathing, Rgb{9, 8, 7}, 30));
    CHECK_EQ(breathing.size(), 15u);
    CHECK_EQ(breathing[0][1], 2);
    CHECK_EQ(breathing[0][3], 30);  // GCC simple-18 breathing uses the selected brightness
    checkBankGroup(breathing, 3, 0xB0, 2, Rgb{9, 8, 7});

    const auto rainbow = packetsFor(make(Effect::Rainbow, Rgb{9, 8, 7}, 60));
    CHECK_EQ(rainbow.size(), 3u);  // GCC cycle writes only mode packets
    CHECK_EQ(rainbow[0][1], 3);
    CHECK_EQ(rainbow[0][3], 59);  // round(60% of 99)
    CHECK_EQ(rainbow[0][5], 1);
    CHECK_EQ(rainbow[1][5], 4);
    CHECK_EQ(rainbow[2][5], 5);
}

TEST(fusion2gpu_volatile_packet_allowlist) {
    CHECK(isAllowedVolatile(modePacket(1, kModeStatic, kSpeedNormal, kBrightnessMax)));
    CHECK(isAllowedVolatile(modePacket(4, kModeStatic, kSpeedNormal, kBrightnessMax)));
    CHECK(isAllowedVolatile(modePacket(5, kModeStatic, kSpeedNormal, kBrightnessMax)));
    CHECK(isAllowedVolatile(bankColorPacket(1, 0, kModeStatic, Rgb{1, 2, 3})));
    CHECK(isAllowedVolatile(bankColorPacket(4, 3, kModeBreathing, Rgb{1, 2, 3})));
    CHECK(isAllowedVolatile(bankColorPacket(5, 2, kModeStatic, Rgb{1, 2, 3})));
    for (Effect e : {Effect::Static, Effect::Breathing, Effect::Rainbow})
        for (const Packet& p : packetsFor(make(e, Rgb{9, 8, 7}, 60))) CHECK(isAllowedVolatile(p));

    CHECK(!isAllowedVolatile(Packet{0xAA, 0, 0, 0, 0, 0, 0, 0}));
    CHECK(!isAllowedVolatile(Packet{0xAB, 0, 0, 0, 0, 0, 0, 0}));  // OpenRGB-only probe, not GCC-proven
    CHECK(!isAllowedVolatile(Packet{0x00, 0, 0, 0, 0, 0, 0, 0}));
    CHECK(!isAllowedVolatile(Packet{0x88, 9, 2, 0x63, 0, 1, 0, 0}));
    CHECK(!isAllowedVolatile(Packet{0x88, 1, 2, 100, 0, 1, 0, 0}));
    CHECK(!isAllowedVolatile(Packet{0x88, 1, 2, 0x63, 1, 1, 0, 0}));
    CHECK(!isAllowedVolatile(Packet{0x88, 1, 2, 0x63, 0, 2, 0, 0}));
    CHECK(!isAllowedVolatile(Packet{0x88, 1, 2, 0x63, 0, 3, 0, 0}));
    CHECK(!isAllowedVolatile(Packet{0x40, 1, 2, 3, 4, 0, 0, 0}));  // GCC gradient-only helper; unused here
    CHECK(!isAllowedVolatile(Packet{0xB4, 1, 1, 2, 3, 1, 2, 3}));
    CHECK(!isAllowedVolatile(Packet{0xB0, 3, 1, 2, 3, 1, 2, 3}));
}
