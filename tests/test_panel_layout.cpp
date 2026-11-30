#include "check.h"
#include "core/panel_layout.h"

using namespace rl;

static float cx(const RectF& r) { return r.x + r.w / 2; }
static float cy(const RectF& r) { return r.y + r.h / 2; }
static PanelHitResult hitAt(const PanelLayout& l, const RectF& r, int favorites = kFavoriteSlots) {
    return panelHitTest(l, cx(r), cy(r), favorites);
}

TEST(panel_hit_test_every_control) {
    for (bool picker : {false, true}) {
        const PanelLayout l = panelLayout(picker);
        CHECK(hitAt(l, l.power).kind == PanelHit::Power);
        for (int i = 0; i < 3; ++i) {
            const auto h = hitAt(l, l.effects[i]);
            CHECK(h.kind == PanelHit::Effect);
            CHECK_EQ(h.index, i);
        }
        for (int i = 0; i < 8; ++i) {
            const auto h = hitAt(l, l.swatches[i]);
            CHECK(h.kind == PanelHit::Swatch);
            CHECK_EQ(h.index, i);
        }
        for (int i = 0; i < kFavoriteSlots; ++i) {
            const auto h = hitAt(l, l.favorites[i]);
            CHECK(h.kind == PanelHit::Favorite);
            CHECK_EQ(h.index, i);
        }
        CHECK(hitAt(l, l.addFavorite).kind == PanelHit::AddFavorite);
        CHECK(hitAt(l, l.pickerToggle).kind == PanelHit::PickerToggle);
        CHECK(hitAt(l, l.brightness).kind == PanelHit::Brightness);
        CHECK(hitAt(l, l.balance).kind == PanelHit::Balance);
        for (const RectF& d : l.devices) CHECK(hitAt(l, d).kind == PanelHit::None);
        CHECK(panelHitTest(l, 2, 2, kFavoriteSlots).kind == PanelHit::None);
    }
}

TEST(panel_picker_controls_only_when_open) {
    const PanelLayout closed = panelLayout(false);
    const PanelLayout open = panelLayout(true);
    CHECK(open.height > closed.height);
    CHECK(hitAt(open, open.satVal).kind == PanelHit::SatVal);
    CHECK(hitAt(open, open.hue).kind == PanelHit::Hue);
    CHECK(hitAt(open, open.hexBox).kind == PanelHit::HexBox);
    CHECK(closed.satVal.w == 0 && closed.hue.w == 0 && closed.hexBox.w == 0);
    // The level sliders move down by exactly the picker's height.
    CHECK(open.brightness.y - closed.brightness.y == open.height - closed.height);
}

TEST(panel_empty_favorite_slots_are_not_clickable) {
    const PanelLayout l = panelLayout(false);
    CHECK(hitAt(l, l.favorites[0], 0).kind == PanelHit::None);
    CHECK(hitAt(l, l.favorites[1], 2).kind == PanelHit::Favorite);
    CHECK(hitAt(l, l.favorites[2], 2).kind == PanelHit::None);
}

TEST(panel_controls_fit_inside) {
    for (bool picker : {false, true}) {
        const PanelLayout l = panelLayout(picker);
        auto inside = [&](const RectF& r) {
            return r.x >= 0 && r.y >= 0 && r.x + r.w <= l.width && r.y + r.h <= l.height;
        };
        CHECK(inside(l.power) && inside(l.pickerToggle) && inside(l.addFavorite));
        CHECK(inside(l.brightness) && inside(l.balance) && inside(l.hint));
        CHECK(inside(l.effectCard) && inside(l.colorCard) && inside(l.levelCard));
        for (const auto& r : l.devices) CHECK(inside(r));
        for (const auto& r : l.swatches) CHECK(inside(r));
        for (const auto& r : l.favorites) CHECK(inside(r));
        for (const auto& r : l.effects) CHECK(inside(r));
        if (picker) CHECK(inside(l.satVal) && inside(l.hue) && inside(l.hexBox) && inside(l.preview));
    }
}

TEST(panel_cards_do_not_overlap) {
    for (bool picker : {false, true}) {
        const PanelLayout l = panelLayout(picker);
        CHECK(l.effectCard.y + l.effectCard.h <= l.colorCard.y);
        CHECK(l.colorCard.y + l.colorCard.h <= l.levelCard.y);
        CHECK(l.favorites[0].y >= l.swatches[0].y + l.swatches[0].h);
        if (picker) CHECK(l.satVal.y >= l.favorites[0].y + l.favorites[0].h);
    }
}

TEST(panel_slider_math) {
    const PanelLayout l = panelLayout(false);
    for (const RectF& t : {l.brightnessTrack, l.balanceTrack}) {
        CHECK_EQ(sliderValueAt(t, t.x - 50), 5);
        CHECK_EQ(sliderValueAt(t, t.x), 5);
        CHECK_EQ(sliderValueAt(t, t.x + t.w), 100);
        CHECK_EQ(sliderValueAt(t, t.x + t.w + 50), 100);
        for (int pct : {5, 33, 60, 100}) CHECK_EQ(sliderValueAt(t, sliderKnobX(t, pct)), pct);
    }
}

TEST(panel_picker_math) {
    const PanelLayout l = panelLayout(true);
    const RectF& sv = l.satVal;
    float s = -1, v = -1;
    satValAt(sv, sv.x, sv.y, s, v);
    CHECK(s == 0.0f && v == 1.0f);  // top-left: white
    satValAt(sv, sv.x + sv.w + 20, sv.y + sv.h + 20, s, v);
    CHECK(s == 1.0f && v == 0.0f);  // clamped bottom-right: black
    CHECK(hueAt(l.hue, l.hue.x - 10) == 0.0f);
    CHECK(hueAt(l.hue, l.hue.x + l.hue.w) == 360.0f);
    CHECK(hueAt(l.hue, l.hue.x + l.hue.w / 2) == 180.0f);
}

TEST(panel_swatch_index) {
    CHECK_EQ(swatchIndexOf(kSwatches[0]), 0);
    CHECK_EQ(swatchIndexOf(kSwatches[7]), 7);
    CHECK_EQ(swatchIndexOf(Rgb{1, 2, 3}), -1);
}

TEST(panel_swatches_avoid_blue_green_mixes) {
    // The target DIMMs have a relatively weak blue channel, so colors mixing significant
    // blue and green are the hardest to match across devices. Presets stay in the reliable
    // part of the gamut: warm/green colors with B=0, or pure blue with G=0.
    for (const Rgb c : kSwatches) CHECK(c.b == 0 || c.g == 0);
}

TEST(panel_place_bottom_taskbar) {
    const RectI work{0, 0, 1920, 1032};
    const RectI icon{1700, 1040, 1724, 1064};
    const RectI r = placePanel(icon, work, 300, 290);
    CHECK_EQ(r.bottom, 1032 - 12);
    CHECK_EQ(r.right - r.left, 300);
    CHECK(r.left <= 1712 && r.right >= 1712);  // over the icon
}

TEST(panel_place_clamps_to_right_edge) {
    const RectI r = placePanel(RectI{1900, 1040, 1916, 1064}, RectI{0, 0, 1920, 1032}, 300, 290);
    CHECK_EQ(r.right, 1920 - 12);
}

TEST(panel_place_top_and_left_taskbars) {
    const RectI top = placePanel(RectI{1700, 4, 1724, 28}, RectI{0, 48, 1920, 1080}, 300, 290);
    CHECK_EQ(top.top, 48 + 12);
    const RectI left = placePanel(RectI{10, 900, 34, 924}, RectI{48, 0, 1920, 1080}, 300, 290);
    CHECK_EQ(left.left, 48 + 12);
    CHECK(left.top <= 912 && left.bottom >= 912);
}

TEST(panel_place_unknown_icon_uses_corner) {
    const RectI r = placePanel(RectI{0, 0, 0, 0}, RectI{0, 0, 1920, 1032}, 300, 290);
    CHECK_EQ(r.right, 1920 - 12);
    CHECK_EQ(r.bottom, 1032 - 12);
}

TEST(panel_reopen_guard) {
    // Clicking the tray icon while the panel is open first deactivates (hides) the panel;
    // that same click must not reopen it.
    CHECK(!shouldOpenPanelOnTrayClick(false, 1000, 1200));
    CHECK(shouldOpenPanelOnTrayClick(false, 1000, 1500));
    CHECK(shouldOpenPanelOnTrayClick(false, 0, 100));  // never hidden yet
}

TEST(throttle_limits_rate_and_flushes_last) {
    ApplyThrottle t(40);
    CHECK(t.request(1000));    // first change applies at once
    CHECK(!t.request(1010));   // too soon: pending
    CHECK(!t.request(1020));
    CHECK(t.pending());
    CHECK(!t.flushDue(1030));  // still too soon
    CHECK(t.flushDue(1040));   // the latest value goes out
    CHECK(!t.pending());
    CHECK(!t.flushDue(2000));  // nothing pending
    CHECK(t.request(2000));
}
