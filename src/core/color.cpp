#include "core/color.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace rl {

Hsv rgbToHsv(Rgb c) {
    const float r = c.r / 255.0f, g = c.g / 255.0f, b = c.b / 255.0f;
    const float mx = std::max({r, g, b}), mn = std::min({r, g, b}), d = mx - mn;
    Hsv out;
    out.v = mx;
    out.s = mx > 0 ? d / mx : 0;
    if (d > 0) {
        float h;
        if (mx == r) h = std::fmod((g - b) / d, 6.0f);
        else if (mx == g) h = (b - r) / d + 2.0f;
        else h = (r - g) / d + 4.0f;
        h *= 60.0f;
        out.h = h < 0 ? h + 360.0f : h;
    }
    return out;
}

static uint8_t channel(float v) { return (uint8_t)std::clamp((int)std::lround(v * 255.0f), 0, 255); }

Rgb hsvToRgb(Hsv in) {
    const float h = std::fmod(std::fmod(in.h, 360.0f) + 360.0f, 360.0f) / 60.0f;
    const float s = std::clamp(in.s, 0.0f, 1.0f), v = std::clamp(in.v, 0.0f, 1.0f);
    const float c = v * s, x = c * (1.0f - std::fabs(std::fmod(h, 2.0f) - 1.0f)), m = v - c;
    float r = 0, g = 0, b = 0;
    switch ((int)h) {
        case 0: r = c, g = x; break;
        case 1: r = x, g = c; break;
        case 2: g = c, b = x; break;
        case 3: g = x, b = c; break;
        case 4: r = x, b = c; break;
        default: r = c, b = x; break;
    }
    return Rgb{channel(r + m), channel(g + m), channel(b + m)};
}

std::string appendHexInput(const std::string& current, char ch) {
    if (current.size() >= 6 || !std::isxdigit((unsigned char)ch)) return current;
    return current + (char)std::toupper((unsigned char)ch);
}

std::string backspaceHexInput(const std::string& current) {
    return current.empty() ? current : current.substr(0, current.size() - 1);
}

}  // namespace rl