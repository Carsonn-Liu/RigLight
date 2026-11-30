#include "core/ene_dram.h"

#include <algorithm>
#include <cmath>

#include "core/effects.h"

namespace rl::ene {

bool isAdataE6k5(const std::string& firmware) {
    return firmware.find("AUDA0-E6K5") != std::string::npos ||
           firmware.find("AUMA0-E6K5") != std::string::npos;
}

bool Profile::supported() const { return isAdataE6k5(firmware) && ledCount > 0 && ledCount <= 30; }

static void append(std::vector<WriteOp>& v, uint16_t reg, uint8_t value) { v.push_back({reg, value}); }

static Rgb memoryColor(Rgb color, int greenGainPct, int cyanGreenGainPct) {
    greenGainPct = std::clamp(greenGainPct, 0, 100);
    cyanGreenGainPct = std::clamp(cyanGreenGainPct, 0, 100);
    int effectiveGreenGain = greenGainPct;
    if (color.b > color.r) {
        // Blue-dominant colors expose the DIMMs' relatively weak blue channel. Blend toward
        // the cyan gain only in that hue region; orange/warm colors have B <= R and stay exact.
        const double dominance = (double)(color.b - color.r) / 255.0;
        effectiveGreenGain = (int)std::lround(greenGainPct + (cyanGreenGainPct - greenGainPct) * dominance);
    }
    color.g = (uint8_t)((color.g * effectiveGreenGain + 50) / 100);
    return color;
}

std::vector<WriteOp> colorBufferWrites(uint16_t base, int ledCount, Rgb color) {
    std::vector<WriteOp> v;
    // ENE's wire order is R,B,G for each LED.
    for (int led = 0; led < ledCount; ++led) {
        append(v, base + led * 3 + 0, color.r);
        append(v, base + led * 3 + 1, color.b);
        append(v, base + led * 3 + 2, color.g);
    }
    return v;
}

std::vector<WriteOp> directStaticScript(const Profile& p, Rgb color) {
    std::vector<WriteOp> v;
    // Assert direct mode before and after the frame; validated against AUDA0-E6K5-0101.
    append(v, kRegMode, 1);
    append(v, kRegApply, 1);
    append(v, kRegDirect, 1);
    append(v, kRegApply, 1);
    auto colors = colorBufferWrites(kRegColorsDirectV2, p.ledCount, color);
    v.insert(v.end(), colors.begin(), colors.end());
    append(v, kRegDirect, 1);
    append(v, kRegApply, 1);
    return v;
}

std::vector<WriteOp> offScript() {
    return {{kRegMode, 0},     {kRegSpeed, 0}, {kRegDirection, 0}, {kRegApply, 1},
            {kRegDirect, 0},   {kRegApply, 1}};
}

std::vector<WriteOp> hardwareEffectScript(const Profile& p, Effect effect, Rgb color) {
    std::vector<WriteOp> v;
    append(v, kRegDirect, 0);
    append(v, kRegApply, 1);
    if (effect == Effect::Breathing) {
        auto colors = colorBufferWrites(kRegColorsEffectV2, p.ledCount, color);
        v.insert(v.end(), colors.begin(), colors.end());
    }
    append(v, kRegMode, effect == Effect::Breathing ? 2 : 5);
    append(v, kRegSpeed, 2);
    append(v, kRegDirection, 0);
    append(v, kRegApply, 1);
    return v;
}

static std::vector<WriteOp> hardwareStaticScript(const Profile& p, Rgb color) {
    std::vector<WriteOp> v;
    append(v, kRegDirect, 0);
    append(v, kRegApply, 1);
    auto colors = colorBufferWrites(kRegColorsEffectV2, p.ledCount, color);
    v.insert(v.end(), colors.begin(), colors.end());
    append(v, kRegMode, 1);
    append(v, kRegSpeed, 0);
    append(v, kRegDirection, 0);
    append(v, kRegApply, 1);
    return v;
}

std::vector<WriteOp> releaseScript(const Profile& p, const LightState& s, int greenGainPct,
                                   int cyanGreenGainPct) {
    if (!s.on) return offScript();
    const Rgb scaled = memoryColor(scaleColor(s.color, clampBrightness(s.brightness) / 100.0),
                                   greenGainPct, cyanGreenGainPct);
    if (s.effect == Effect::Static) return hardwareStaticScript(p, scaled);
    return hardwareEffectScript(p, s.effect, scaled);
}

std::vector<WriteOp> scriptFor(const Profile& p, const LightState& s, int greenGainPct,
                               int cyanGreenGainPct) {
    if (!s.on) return offScript();
    const Rgb scaled = memoryColor(scaleColor(s.color, clampBrightness(s.brightness) / 100.0),
                                   greenGainPct, cyanGreenGainPct);
    if (s.effect == Effect::Static) return hardwareStaticScript(p, scaled);
    return hardwareEffectScript(p, s.effect, scaled);
}

bool writesOnlyLightingRegisters(const std::vector<WriteOp>& ops, int ledCount) {
    const uint16_t directEnd = kRegColorsDirectV2 + ledCount * 3 - 1;
    const uint16_t effectEnd = kRegColorsEffectV2 + ledCount * 3 - 1;
    for (const WriteOp& op : ops) {
        const bool control = op.reg >= kRegDirect && op.reg <= kRegDirection;
        const bool apply = op.reg == kRegApply;
        const bool direct = op.reg >= kRegColorsDirectV2 && op.reg <= directEnd;
        const bool effect = op.reg >= kRegColorsEffectV2 && op.reg <= effectEnd;
        if (!control && !apply && !direct && !effect) return false;
    }
    return true;
}

}  // namespace rl::ene
