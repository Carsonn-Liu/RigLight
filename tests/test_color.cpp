#include "check.h"
#include "core/color.h"

using namespace rl;

TEST(color_hsv_primaries) {
    CHECK(hsvToRgb({0, 1, 1}) == (Rgb{255, 0, 0}));
    CHECK(hsvToRgb({120, 1, 1}) == (Rgb{0, 255, 0}));
    CHECK(hsvToRgb({240, 1, 1}) == (Rgb{0, 0, 255}));
    CHECK(hsvToRgb({360, 1, 1}) == (Rgb{255, 0, 0}));  // wraps
    CHECK(hsvToRgb({200, 0, 1}) == (Rgb{255, 255, 255}));
    CHECK(hsvToRgb({200, 1, 0}) == (Rgb{0, 0, 0}));
}

TEST(color_hsv_round_trip) {
    for (Rgb c : {Rgb{255, 106, 0}, Rgb{0, 211, 255}, Rgb{18, 52, 86}, Rgb{255, 255, 255}, Rgb{0, 0, 0},
                  Rgb{64, 255, 0}, Rgb{128, 0, 200}}) {
        CHECK(hsvToRgb(rgbToHsv(c)) == c);
    }
}

TEST(color_rgb_to_hsv_values) {
    const Hsv o = rgbToHsv({255, 106, 0});
    CHECK(o.s == 1.0f && o.v == 1.0f);
    CHECK(o.h > 24.0f && o.h < 26.0f);
    const Hsv g = rgbToHsv({128, 128, 128});
    CHECK(g.s == 0.0f);
}

TEST(color_hex_input_filter) {
    // The panel's hex box accepts up to 6 hex digits, upper-cased; anything else is ignored.
    std::string s;
    for (char ch : std::string("#a1z2B3c4d")) s = appendHexInput(s, ch);
    CHECK_STR(s, "A12B3C");
    CHECK_STR(appendHexInput("A12B3C", 'F'), "A12B3C");
    CHECK_STR(backspaceHexInput("A1"), "A");
    CHECK_STR(backspaceHexInput(""), "");
}
