#pragma once
#include <array>
#include <cstdint>
#include <vector>

#include "core/light_state.h"

namespace rl::fusion2gpu {

using Packet = std::array<uint8_t, 8>;
inline constexpr uint8_t kI2cAddress = 0x71;
inline constexpr uint8_t kModeStatic = 1;
inline constexpr uint8_t kModeBreathing = 2;
inline constexpr uint8_t kModeColorCycle = 3;
inline constexpr uint8_t kBrightnessMax = 0x63;
inline constexpr uint8_t kSpeedNormal = 2;
inline constexpr std::array<int, 3> kGccSimple18Areas{1, 4, 5};

bool isPersistent(const Packet& p);
bool isAllowedVolatile(const Packet& p);
Packet modePacket(int area, uint8_t mode, uint8_t speed, uint8_t brightness);
Packet bankColorPacket(int area, int bankIndex, uint8_t mode, Rgb color);
std::vector<Packet> packetsFor(const LightState& s);

}  // namespace rl::fusion2gpu
