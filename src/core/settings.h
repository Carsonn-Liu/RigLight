#pragma once
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/light_state.h"

namespace rl {

// How far ahead (ms) the RAM's frames run, to make up for any delay in iCUE pushing colors to
// the DIMMs. Board and RAM share one clock, so the default is 0. Advanced ini key
// `ram_lead_ms` (0-2000); written only when it differs from the default.
inline constexpr int kDefaultRamLeadMs = 0;
// Optional memory-only calibration. Defaults reproduce the vendor software exactly (no
// correction). `mem_green_gain` applies to all colors; `mem_cyan_green_gain` is blended in
// only as blue dominates red, so cyan/sky-blue can be corrected without damaging orange.
inline constexpr int kDefaultMemGreenGainPct = 100;
inline constexpr int kDefaultMemCyanGreenGainPct = 100;
// Brightness of the motherboard, ARGB fans and GPU relative to the RAM (5-100 %). GCC ignores
// brightness for ENE DIMMs but drives the other parts at its default level 2 (HSL lightness
// 0.3 of 0.5 = 60 %); the default reproduces that balance. Advanced ini key `board_gain`;
// written only when it differs from the default.
inline constexpr int kDefaultBoardGainPct = 60;

std::string serializeSettings(const LightState& s, int ramLeadMs = kDefaultRamLeadMs,
                              int memGreenGainPct = kDefaultMemGreenGainPct,
                              int memCyanGreenGainPct = kDefaultMemCyanGreenGainPct,
                              int boardGainPct = kDefaultBoardGainPct,
                              const std::vector<Rgb>& favorites = {});
// Missing or garbled keys keep their LightState{} default; brightness is clamped.
LightState parseSettings(std::string_view text);
int parseRamLeadMs(std::string_view text);
int parseMemGreenGain(std::string_view text);
int parseMemCyanGreenGain(std::string_view text);
int parseBoardGain(std::string_view text);

// User-saved panel colors, oldest first (ini key `favorites=RRGGBB,RRGGBB,...`).
inline constexpr size_t kMaxFavorites = 7;
std::vector<Rgb> parseFavorites(std::string_view text);
std::vector<Rgb> addFavorite(std::vector<Rgb> list, Rgb c);  // no duplicates; drops the oldest when full
std::vector<Rgb> removeFavorite(std::vector<Rgb> list, size_t index);
// "on" | "off" | "static:RRGGBB[:pct]" | "breathing:RRGGBB[:pct]" | "rainbow[:pct]".
// Every form except "off" turns the lights on. Unset parts are taken from `base`.
std::optional<LightState> parseStateSpec(std::string_view spec, const LightState& base);

}  // namespace rl
