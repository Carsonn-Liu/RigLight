#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "core/light_state.h"

// ADATA DDR5 ENE RGB controller register-script builder. Pure logic; win/ene_ram executes it
// through CTIIO. Only the validated AUDA0-E6K5 v2 layout used by the target DIMMs is writable.
namespace rl::ene {

inline constexpr uint16_t kRegDeviceName = 0x1000;
inline constexpr uint16_t kRegConfigTable = 0x1C00;
inline constexpr uint16_t kRegColorsDirectV2 = 0x8100;
inline constexpr uint16_t kRegColorsEffectV2 = 0x8160;
inline constexpr uint16_t kRegDirect = 0x8020;
inline constexpr uint16_t kRegMode = 0x8021;
inline constexpr uint16_t kRegSpeed = 0x8022;
inline constexpr uint16_t kRegDirection = 0x8023;
inline constexpr uint16_t kRegApply = 0x80A0;

struct DeviceId {
    uint8_t controller = 0;
    uint8_t address = 0;
    bool operator==(const DeviceId&) const = default;
};

struct Profile {
    std::string firmware;
    int ledCount = 0;
    bool supported() const;
};

struct WriteOp {
    uint16_t reg = 0;
    uint8_t value = 0;
    bool operator==(const WriteOp&) const = default;
};

bool isAdataE6k5(const std::string& firmware);
std::vector<WriteOp> colorBufferWrites(uint16_t base, int ledCount, Rgb color);
std::vector<WriteOp> directStaticScript(const Profile& p, Rgb color);
std::vector<WriteOp> offScript();
std::vector<WriteOp> hardwareEffectScript(const Profile& p, Effect effect, Rgb color);
// Clean-exit handoff: static direct mode is converted to the controller's own static effect so
// other RGB software can take over; animated/off states already use controller effects.
std::vector<WriteOp> releaseScript(const Profile& p, const LightState& s, int greenGainPct = 100,
                                   int cyanGreenGainPct = 100);
std::vector<WriteOp> scriptFor(const Profile& p, const LightState& s, int greenGainPct = 100,
                               int cyanGreenGainPct = 100);
bool writesOnlyLightingRegisters(const std::vector<WriteOp>& ops, int ledCount);

}  // namespace rl::ene
