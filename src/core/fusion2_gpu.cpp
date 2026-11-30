#include "core/fusion2_gpu.h"

#include "core/effects.h"

namespace rl::fusion2gpu {

static uint8_t gpuBrightness(int percent) {
    percent = clampBrightness(percent);
    return (uint8_t)((percent * kBrightnessMax + 50) / 100);
}

static bool isGccSimple18Area(int area) {
    for (int allowed : kGccSimple18Areas)
        if (area == allowed) return true;
    return false;
}

static int bankBaseForArea(int area) {
    if (!isGccSimple18Area(area)) return -1;
    return 0xB0 + (area - 1) * 4;
}

bool isPersistent(const Packet& p) { return p[0] == 0xAA; }
bool isAllowedVolatile(const Packet& p) {
    if (isPersistent(p)) return false;
    if (p[0] == 0x88) {
        return p[1] >= kModeStatic && p[1] <= kModeColorCycle && p[2] == kSpeedNormal &&
               p[3] <= kBrightnessMax && p[4] == 0 && isGccSimple18Area(p[5]) && p[6] == 0 && p[7] == 0;
    }
    for (int area : kGccSimple18Areas) {
        const int base = bankBaseForArea(area);
        if (p[0] >= base && p[0] < base + 4) {
            return (p[1] == kModeStatic || p[1] == kModeBreathing) && p[2] == p[5] && p[3] == p[6] && p[4] == p[7];
        }
    }
    return false;
}

Packet modePacket(int area, uint8_t mode, uint8_t speed, uint8_t brightness) {
    return Packet{0x88, mode, speed, brightness, 0, (uint8_t)area, 0, 0};
}

Packet bankColorPacket(int area, int bankIndex, uint8_t mode, Rgb color) {
    return Packet{(uint8_t)(bankBaseForArea(area) + bankIndex), mode, color.r, color.g, color.b,
                  color.r, color.g, color.b};
}

std::vector<Packet> packetsFor(const LightState& s) {
    std::vector<Packet> out;
    const bool on = s.on;
    const uint8_t brightness = on ? gpuBrightness(s.brightness) : 0;
    const Rgb color = on ? s.color : Rgb{};
    uint8_t mode = kModeStatic;
    if (on && s.effect == Effect::Breathing) mode = kModeBreathing;
    else if (on && s.effect == Effect::Rainbow) mode = kModeColorCycle;

    for (int area : kGccSimple18Areas) out.push_back(modePacket(area, mode, kSpeedNormal, brightness));
    if (mode == kModeColorCycle) return out;

    for (int area : kGccSimple18Areas)
        for (int bank = 0; bank < 4; ++bank) out.push_back(bankColorPacket(area, bank, mode, color));
    return out;
}

}  // namespace rl::fusion2gpu
