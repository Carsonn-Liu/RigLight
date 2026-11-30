#pragma once
#include <string>

#include "core/light_state.h"

namespace rl {

struct Hsv {
    float h = 0;  // degrees, 0..360
    float s = 0;  // 0..1
    float v = 0;  // 0..1
};

Hsv rgbToHsv(Rgb c);
Rgb hsvToRgb(Hsv c);  // rounds to the nearest 8-bit value

// Hex-box editing for the panel's color picker: at most 6 upper-case hex digits.
std::string appendHexInput(const std::string& current, char ch);
std::string backspaceHexInput(const std::string& current);

}  // namespace rl