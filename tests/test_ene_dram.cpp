#include "check.h"
#include "core/ene_dram.h"

using namespace rl;
using namespace rl::ene;

static Profile adata8() {
    Profile p;
    p.firmware = "AUDA0-E6K5-0101";
    p.ledCount = 8;
    return p;
}

TEST(ene_profile_supports_only_validated_firmware) {
    CHECK(isAdataE6k5("AUDA0-E6K5-0101"));
    CHECK(adata8().supported());
    CHECK(!isAdataE6k5("some other controller"));
    Profile bad = adata8();
    bad.ledCount = 0;
    CHECK(!bad.supported());
}

TEST(ene_color_buffer_wire_order_is_rbg) {
    const auto ops = colorBufferWrites(kRegColorsDirectV2, 2, Rgb{10, 20, 30});
    CHECK_EQ(ops.size(), 6u);
    CHECK_EQ(ops[0].reg, kRegColorsDirectV2);
    CHECK_EQ(ops[0].value, 10);  // R
    CHECK_EQ(ops[1].value, 30);  // B
    CHECK_EQ(ops[2].value, 20);  // G
    CHECK_EQ(ops[3].reg, kRegColorsDirectV2 + 3);
}

TEST(ene_direct_static_script_matches_validated_sequence) {
    const auto ops = directStaticScript(adata8(), Rgb{10, 20, 30});
    CHECK_EQ(ops.size(), 30u);  // mode/direct sequence + 8*3 LED bytes + final direct/apply
    CHECK_EQ(ops[0].reg, kRegMode);
    CHECK_EQ(ops[0].value, 1);
    CHECK_EQ(ops[1].reg, kRegApply);
    CHECK_EQ(ops[2].reg, kRegDirect);
    CHECK_EQ(ops[2].value, 1);
    CHECK_EQ(ops[4].reg, kRegColorsDirectV2);
    CHECK_EQ(ops[27].reg, kRegColorsDirectV2 + 23);
    CHECK_EQ(ops[28].reg, kRegDirect);
    CHECK_EQ(ops[29].reg, kRegApply);
    CHECK(writesOnlyLightingRegisters(ops, 8));
}

TEST(ene_off_script_turns_effect_and_direct_mode_off) {
    const auto ops = offScript();
    CHECK_EQ(ops.size(), 6u);
    CHECK_EQ(ops[0].reg, kRegMode);
    CHECK_EQ(ops[0].value, 0);
    CHECK_EQ(ops[4].reg, kRegDirect);
    CHECK_EQ(ops[4].value, 0);
    CHECK(writesOnlyLightingRegisters(ops, 8));
}

TEST(ene_breathing_uses_effect_color_buffer) {
    const auto ops = hardwareEffectScript(adata8(), Effect::Breathing, Rgb{10, 20, 30});
    CHECK_EQ(ops.size(), 30u);
    CHECK_EQ(ops[0].reg, kRegDirect);
    CHECK_EQ(ops[0].value, 0);
    CHECK_EQ(ops[2].reg, kRegColorsEffectV2);
    CHECK_EQ(ops[26].reg, kRegMode);
    CHECK_EQ(ops[26].value, 2);
    CHECK_EQ(ops[27].reg, kRegSpeed);
    CHECK_EQ(ops[29].reg, kRegApply);
    CHECK(writesOnlyLightingRegisters(ops, 8));
}

TEST(ene_rainbow_writes_no_effect_color_buffer) {
    const auto ops = hardwareEffectScript(adata8(), Effect::Rainbow, Rgb{10, 20, 30});
    CHECK_EQ(ops.size(), 6u);
    CHECK_EQ(ops[2].reg, kRegMode);
    CHECK_EQ(ops[2].value, 5);
    CHECK(writesOnlyLightingRegisters(ops, 8));
}

TEST(ene_script_for_scales_brightness) {
    LightState s;
    s.on = true;
    s.effect = Effect::Static;
    s.color = Rgb{200, 100, 50};
    s.brightness = 50;
    const auto ops = scriptFor(adata8(), s);
    CHECK_EQ(ops[2].value, 100);  // R scaled to 50%
    CHECK_EQ(ops[3].value, 25);   // B scaled to 50% (wire order R,B,G)
    CHECK_EQ(ops[4].value, 50);   // G scaled to 50%; memory correction defaults to vendor-exact 100%
}

TEST(ene_script_for_static_matches_vendor_hardware_static_mode) {
    LightState s;
    s.on = true;
    s.effect = Effect::Static;
    s.color = Rgb{0x00, 0xD3, 0xFF};
    s.brightness = 100;
    const auto ops = scriptFor(adata8(), s);
    CHECK_EQ(ops.size(), 30u);
    CHECK_EQ(ops[0].reg, kRegDirect);
    CHECK_EQ(ops[0].value, 0);
    CHECK_EQ(ops[2].reg, kRegColorsEffectV2);
    CHECK_EQ(ops[2].value, 0x00);  // R, wire order R,B,G
    CHECK_EQ(ops[3].value, 0xFF);  // B
    CHECK_EQ(ops[4].value, 0xD3);  // G
    CHECK_EQ(ops[26].reg, kRegMode);
    CHECK_EQ(ops[26].value, 1);
    CHECK(writesOnlyLightingRegisters(ops, 8));
}

TEST(ene_release_static_uses_effect_buffer_and_leaves_direct_mode) {
    LightState s;
    s.on = true;
    s.effect = Effect::Static;
    s.color = Rgb{200, 100, 50};
    s.brightness = 50;
    const auto ops = releaseScript(adata8(), s);
    CHECK_EQ(ops.size(), 30u);
    CHECK_EQ(ops[0].reg, kRegDirect);
    CHECK_EQ(ops[0].value, 0);
    CHECK_EQ(ops[2].reg, kRegColorsEffectV2);
    CHECK_EQ(ops[2].value, 100);  // R scaled to 50%
    CHECK_EQ(ops[3].value, 25);   // B scaled, wire order R,B,G
    CHECK_EQ(ops[4].value, 50);   // G scaled; memory correction defaults to vendor-exact 100%
    CHECK_EQ(ops[26].reg, kRegMode);
    CHECK_EQ(ops[26].value, 1);   // hardware static, not host direct mode
    for (const WriteOp& op : ops)
        CHECK(!(op.reg >= kRegColorsDirectV2 && op.reg < kRegColorsDirectV2 + 24));
    CHECK(writesOnlyLightingRegisters(ops, 8));
}

TEST(ene_cyan_green_gain_only_reduces_green_in_blue_dominant_colors) {
    LightState cyan;
    cyan.on = true;
    cyan.effect = Effect::Static;
    cyan.color = Rgb{0x00, 0xD3, 0xFF};
    cyan.brightness = 100;
    const auto cyanOps = scriptFor(adata8(), cyan, 100, 50);
    CHECK_EQ(cyanOps[2].value, 0x00);   // R
    CHECK_EQ(cyanOps[3].value, 0xFF);   // B
    CHECK_EQ(cyanOps[4].value, 0x6A);   // G: 211 at 50%, rounded

    LightState orange = cyan;
    orange.color = Rgb{0xFF, 0x5A, 0x00};
    const auto orangeOps = scriptFor(adata8(), orange, 100, 50);
    CHECK_EQ(orangeOps[2].value, 0xFF);
    CHECK_EQ(orangeOps[3].value, 0x00);
    CHECK_EQ(orangeOps[4].value, 0x5A);  // no blue dominance: cyan gain does not damage orange

    LightState violet = cyan;
    violet.color = Rgb{0xFF, 0x40, 0xFF};
    const auto violetOps = scriptFor(adata8(), violet, 100, 50);
    CHECK_EQ(violetOps[4].value, 0x40);  // R == B, so this is not a cyan/blue-dominant color
}

TEST(ene_cyan_gain_interpolates_by_blue_dominance) {
    LightState s;
    s.on = true;
    s.effect = Effect::Static;
    s.color = Rgb{0x40, 0xC8, 0xC0};  // B exceeds R by half of the 0-255 range
    s.brightness = 100;
    const auto ops = scriptFor(adata8(), s, 100, 50);
    CHECK_EQ(ops[4].value, 0x96);  // effective green gain ~75%, not the full cyan reduction
}

TEST(ene_release_off_and_animated_states_leave_direct_mode) {
    LightState s;
    s.on = false;
    const auto off = releaseScript(adata8(), s);
    CHECK_EQ(off.size(), 6u);
    CHECK_EQ(off[4].reg, kRegDirect);
    CHECK_EQ(off[4].value, 0);
    s.on = true;
    s.effect = Effect::Breathing;
    const auto breathing = releaseScript(adata8(), s);
    CHECK_EQ(breathing[0].reg, kRegDirect);
    CHECK_EQ(breathing[0].value, 0);
}

TEST(ene_register_guard_rejects_spd_or_unknown_registers) {
    CHECK(!writesOnlyLightingRegisters({{0x0000, 0}}, 8));
    CHECK(!writesOnlyLightingRegisters({{0x1000, 0}}, 8));
    CHECK(!writesOnlyLightingRegisters({{0x1C00, 0}}, 8));
    CHECK(!writesOnlyLightingRegisters({{0x9000, 0}}, 8));
}
