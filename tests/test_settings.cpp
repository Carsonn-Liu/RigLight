#include "check.h"
#include "core/settings.h"

using namespace rl;

TEST(settings_defaults_when_empty) {
    const LightState s = parseSettings("");
    CHECK(s == LightState{});
    CHECK(s.on);
    CHECK(s.color == kWarmWhite);
    CHECK(s.effect == Effect::Static);
    CHECK_EQ(s.brightness, 60);
}

TEST(settings_round_trip) {
    LightState s;
    s.on = false;
    s.color = Rgb{0x12, 0xAB, 0xEF};
    s.effect = Effect::Rainbow;
    s.brightness = 35;
    CHECK(parseSettings(serializeSettings(s)) == s);
}

TEST(settings_serialized_format) {
    LightState s;
    CHECK_STR(serializeSettings(s),
              "[lights]\non=1\ncolor=FFB46B\neffect=static\nbrightness=60\n");
}

TEST(settings_garbage_falls_back_per_key) {
    const LightState s = parseSettings(
        "[lights]\r\non=maybe\r\ncolor=zzz\r\neffect=disco\r\nbrightness=abc\r\n");
    CHECK(s == LightState{});
}

TEST(settings_clamps_brightness) {
    CHECK_EQ(parseSettings("brightness=0").brightness, 5);
    CHECK_EQ(parseSettings("brightness=900").brightness, 100);
    CHECK_EQ(parseSettings("brightness=-4").brightness, 5);
    CHECK_EQ(parseSettings("brightness= 42 ").brightness, 42);
}

TEST(settings_handles_crlf_comments_and_case) {
    const LightState s = parseSettings(
        "; comment\r\n# other\r\n[lights]\r\nON=0\r\nColor=#00ff80\r\neffect=Breathing\r\n");
    CHECK(!s.on);
    CHECK(s.color == (Rgb{0x00, 0xFF, 0x80}));
    CHECK(s.effect == Effect::Breathing);
}

TEST(color_hex_parsing) {
    CHECK(parseColorHex("FF0000") == (Rgb{255, 0, 0}));
    CHECK(parseColorHex("#0a0B0c") == (Rgb{10, 11, 12}));
    CHECK(!parseColorHex("FF00"));
    CHECK(!parseColorHex("GG0000"));
    CHECK(!parseColorHex("FF00000"));
    CHECK_STR(colorHex(Rgb{1, 2, 255}), "0102FF");
}

TEST(settings_ram_lead_ms) {
    CHECK_EQ(parseRamLeadMs("[lights]\non=1\n"), kDefaultRamLeadMs);
    CHECK_EQ(parseRamLeadMs("ram_lead_ms=450\r\n"), 450);
    CHECK_EQ(parseRamLeadMs("ram_lead_ms=abc"), kDefaultRamLeadMs);
    CHECK_EQ(parseRamLeadMs("ram_lead_ms=-50"), 0);      // clamped
    CHECK_EQ(parseRamLeadMs("ram_lead_ms=99999"), 2000);  // clamped
    // the lights keys still parse, and serializing keeps a hand-set lead
    LightState s;
    CHECK(parseSettings("ram_lead_ms=450\non=0\n").on == false);
    CHECK_EQ(parseRamLeadMs(serializeSettings(s, 450)), 450);
    CHECK_EQ(parseRamLeadMs(serializeSettings(s)), kDefaultRamLeadMs);
}

TEST(settings_mem_green_gain) {
    CHECK_EQ(parseMemGreenGain("[lights]\non=1\n"), kDefaultMemGreenGainPct);
    CHECK_EQ(parseMemGreenGain("mem_green_gain=25\r\n"), 25);
    CHECK_EQ(parseMemGreenGain("mem_green_gain=abc"), kDefaultMemGreenGainPct);
    CHECK_EQ(parseMemGreenGain("mem_green_gain=-50"), 0);
    CHECK_EQ(parseMemGreenGain("mem_green_gain=999"), 100);
    LightState s;
    CHECK_EQ(parseMemGreenGain(serializeSettings(s, kDefaultRamLeadMs, 25)), 25);
    CHECK_EQ(parseMemGreenGain(serializeSettings(s)), kDefaultMemGreenGainPct);
}

TEST(settings_mem_cyan_green_gain) {
    CHECK_EQ(parseMemCyanGreenGain("[lights]\non=1\n"), kDefaultMemCyanGreenGainPct);
    CHECK_EQ(parseMemCyanGreenGain("mem_cyan_green_gain=60\r\n"), 60);
    CHECK_EQ(parseMemCyanGreenGain("mem_cyan_green_gain=abc"), kDefaultMemCyanGreenGainPct);
    CHECK_EQ(parseMemCyanGreenGain("mem_cyan_green_gain=-50"), 0);
    CHECK_EQ(parseMemCyanGreenGain("mem_cyan_green_gain=999"), 100);
    LightState s;
    CHECK_EQ(parseMemCyanGreenGain(serializeSettings(s, kDefaultRamLeadMs, 100, 60)), 60);
    CHECK_EQ(parseMemCyanGreenGain(serializeSettings(s)), kDefaultMemCyanGreenGainPct);
}

TEST(state_spec_parsing) {
    const LightState base;
    auto off = parseStateSpec("off", base);
    CHECK(off && !off->on && off->color == base.color);
    auto on = parseStateSpec("on", *off);
    CHECK(on && on->on);
    auto st = parseStateSpec("static:FF0000:100", base);
    CHECK(st && st->on && st->effect == Effect::Static && st->color == (Rgb{255, 0, 0}) &&
          st->brightness == 100);
    auto br = parseStateSpec("breathing:00FF00", base);
    CHECK(br && br->effect == Effect::Breathing && br->color == (Rgb{0, 255, 0}) &&
          br->brightness == base.brightness);
    auto rb = parseStateSpec("rainbow:30", base);
    CHECK(rb && rb->effect == Effect::Rainbow && rb->brightness == 30 && rb->color == base.color);
    CHECK(!parseStateSpec("static:nothex", base));
    CHECK(!parseStateSpec("rainbow:abc", base));
    CHECK(!parseStateSpec("disco", base));
    CHECK(!parseStateSpec("", base));
}

TEST(settings_board_gain) {
    CHECK_EQ(parseBoardGain("[lights]\non=1\n"), kDefaultBoardGainPct);
    CHECK_EQ(parseBoardGain("board_gain=60\r\n"), 60);
    CHECK_EQ(parseBoardGain("board_gain=abc"), kDefaultBoardGainPct);
    CHECK_EQ(parseBoardGain("board_gain=0"), kMinBrightness);
    CHECK_EQ(parseBoardGain("board_gain=999"), 100);
    LightState s;
    const std::string text = serializeSettings(s, kDefaultRamLeadMs, kDefaultMemGreenGainPct,
                                               kDefaultMemCyanGreenGainPct, 70);
    CHECK_EQ(parseBoardGain(text), 70);
    CHECK(parseSettings(text) == s);
    CHECK(serializeSettings(s).find("board_gain") == std::string::npos);
}
TEST(settings_favorites_round_trip) {
    CHECK(parseFavorites("[lights]\non=1\n").empty());
    const auto f = parseFavorites("favorites=FF0000, 00ff00,zzzzzz,0000FF\n");
    CHECK_EQ(f.size(), 3u);
    CHECK(f[0] == (Rgb{255, 0, 0}) && f[1] == (Rgb{0, 255, 0}) && f[2] == (Rgb{0, 0, 255}));
    LightState s;
    const std::string text = serializeSettings(s, kDefaultRamLeadMs, kDefaultMemGreenGainPct,
                                               kDefaultMemCyanGreenGainPct, kDefaultBoardGainPct, f);
    CHECK(text.find("favorites=FF0000,00FF00,0000FF\n") != std::string::npos);
    CHECK(parseFavorites(text) == f);
    CHECK(serializeSettings(s).find("favorites") == std::string::npos);
    // Never more than kMaxFavorites, even from a hand-edited file.
    CHECK_EQ(parseFavorites("favorites=010101,020202,030303,040404,050505,060606,070707,080808").size(),
             kMaxFavorites);
}

TEST(settings_favorites_add_remove) {
    std::vector<Rgb> f;
    f = addFavorite(f, Rgb{1, 1, 1});
    f = addFavorite(f, Rgb{2, 2, 2});
    f = addFavorite(f, Rgb{1, 1, 1});  // already saved: unchanged
    CHECK_EQ(f.size(), 2u);
    for (int i = 3; i <= 9; ++i) f = addFavorite(f, Rgb{(uint8_t)i, (uint8_t)i, (uint8_t)i});
    CHECK_EQ(f.size(), kMaxFavorites);
    CHECK(f.front() == (Rgb{3, 3, 3}));  // oldest dropped first
    CHECK(f.back() == (Rgb{9, 9, 9}));
    f = removeFavorite(f, 0);
    CHECK(f.front() == (Rgb{4, 4, 4}));
    CHECK_EQ(removeFavorite(f, 99).size(), f.size());  // out of range: no-op
}