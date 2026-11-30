#include "core/panel_layout.h"

#include <algorithm>
#include <cmath>

namespace rl {

PanelLayout panelLayout(bool pickerOpen) {
    PanelLayout l;
    l.pickerOpen = pickerOpen;
    const float W = 320, pad = 16, cardPad = 12;
    const float inner = W - 2 * pad, content = inner - 2 * cardPad, x0 = pad + cardPad;
    l.width = W;
    l.title = {pad, 14, 200, 22};
    l.subtitle = {pad, 36, 220, 16};
    l.power = {W - pad - 44, 20, 44, 24};
    const float chipW = (inner - 3 * 8) / 4;
    for (int i = 0; i < 4; ++i) l.devices[i] = {pad + i * (chipW + 8), 64, chipW, 24};

    float y = 100;
    l.effectCard = {pad, y, inner, 74};
    l.effectLabel = {x0, y + 10, content, 16};
    for (int i = 0; i < 3; ++i) l.effects[i] = {x0 + i * (content / 3), y + 32, content / 3, 30};
    y += 74 + 10;

    const float sw = 26, gap = (content - 8 * sw) / 7;
    l.colorLabel = {x0, y + 10, 180, 16};
    l.pickerToggle = {x0 + content - 76, y + 8, 76, 20};
    for (int i = 0; i < 8; ++i) l.swatches[i] = {x0 + i * (sw + gap), y + 34, sw, sw};
    for (int i = 0; i < kFavoriteSlots; ++i) l.favorites[i] = {x0 + i * (sw + gap), y + 68, sw, sw};
    l.addFavorite = {x0 + kFavoriteSlots * (sw + gap), y + 68, sw, sw};
    float bottom = y + 68 + sw + 12;
    if (pickerOpen) {
        l.satVal = {x0, bottom, content, 112};
        l.hue = {x0, bottom + 122, content, 14};
        l.hexBox = {x0, bottom + 146, 112, 28};
        l.preview = {x0 + content - 28, bottom + 146, 28, 28};
        bottom += 146 + 28 + 12;
    }
    l.colorCard = {pad, y, inner, bottom - y};
    y = bottom + 10;

    l.levelCard = {pad, y, inner, 112};
    l.brightnessLabel = {x0, y + 10, content, 16};
    l.brightness = {x0, y + 28, content, 26};
    l.brightnessTrack = {x0 + 9, y + 28 + 11, content - 18, 4};
    l.balanceLabel = {x0, y + 60, content, 16};
    l.balance = {x0, y + 78, content, 26};
    l.balanceTrack = {x0 + 9, y + 78 + 11, content - 18, 4};
    y += 112 + 8;
    l.hint = {pad, y, inner, 18};
    l.height = y + 18 + 12;
    return l;
}

PanelHitResult panelHitTest(const PanelLayout& l, float x, float y, int favoriteCount) {
    if (l.power.contains(x, y)) return {PanelHit::Power, -1};
    for (int i = 0; i < 3; ++i)
        if (l.effects[i].contains(x, y)) return {PanelHit::Effect, i};
    for (int i = 0; i < 8; ++i)
        if (l.swatches[i].contains(x, y)) return {PanelHit::Swatch, i};
    for (int i = 0; i < kFavoriteSlots && i < favoriteCount; ++i)
        if (l.favorites[i].contains(x, y)) return {PanelHit::Favorite, i};
    if (l.addFavorite.contains(x, y)) return {PanelHit::AddFavorite, -1};
    if (l.pickerToggle.contains(x, y)) return {PanelHit::PickerToggle, -1};
    if (l.pickerOpen) {
        if (l.satVal.contains(x, y)) return {PanelHit::SatVal, -1};
        if (l.hue.contains(x, y)) return {PanelHit::Hue, -1};
        if (l.hexBox.contains(x, y)) return {PanelHit::HexBox, -1};
    }
    if (l.brightness.contains(x, y)) return {PanelHit::Brightness, -1};
    if (l.balance.contains(x, y)) return {PanelHit::Balance, -1};
    return {};
}

int sliderValueAt(const RectF& track, float x) {
    const float f = std::clamp((x - track.x) / track.w, 0.0f, 1.0f);
    return clampBrightness(kMinBrightness + (int)std::lround(f * (kMaxBrightness - kMinBrightness)));
}

float sliderKnobX(const RectF& track, int pct) {
    const float f = float(clampBrightness(pct) - kMinBrightness) / (kMaxBrightness - kMinBrightness);
    return track.x + f * track.w;
}

float hueAt(const RectF& bar, float x) { return std::clamp((x - bar.x) / bar.w, 0.0f, 1.0f) * 360.0f; }

void satValAt(const RectF& sq, float x, float y, float& s, float& v) {
    s = std::clamp((x - sq.x) / sq.w, 0.0f, 1.0f);
    v = 1.0f - std::clamp((y - sq.y) / sq.h, 0.0f, 1.0f);
}

bool shouldOpenPanelOnTrayClick(bool panelVisible, uint64_t lastHideMs, uint64_t nowMs) {
    if (panelVisible) return false;
    return lastHideMs == 0 || nowMs - lastHideMs >= 400;
}
int swatchIndexOf(Rgb c) {
    for (int i = 0; i < (int)kSwatches.size(); ++i)
        if (kSwatches[i] == c) return i;
    return -1;
}

RectI placePanel(RectI icon, RectI work, int w, int h) {
    const int m = 12;
    const bool known = icon.right > icon.left && icon.bottom > icon.top;
    const int icx = (icon.left + icon.right) / 2, icy = (icon.top + icon.bottom) / 2;
    int x = work.right - m - w, y = work.bottom - m - h;  // default: bottom-right corner
    if (known) {
        if (icon.top >= work.bottom) {  // taskbar at the bottom
            x = icx - w / 2;
            y = work.bottom - m - h;
        } else if (icon.bottom <= work.top) {  // top
            x = icx - w / 2;
            y = work.top + m;
        } else if (icon.left >= work.right) {  // right
            x = work.right - m - w;
            y = icy - h / 2;
        } else if (icon.right <= work.left) {  // left
            x = work.left + m;
            y = icy - h / 2;
        }
    }
    x = std::clamp(x, work.left + m, work.right - m - w);
    y = std::clamp(y, work.top + m, work.bottom - m - h);
    return RectI{x, y, x + w, y + h};
}

bool ApplyThrottle::request(uint64_t now) {
    if (!any_ || now - last_ >= interval_) {
        any_ = true;
        last_ = now;
        pending_ = false;
        return true;
    }
    pending_ = true;
    return false;
}

bool ApplyThrottle::flushDue(uint64_t now) {
    if (pending_ && now - last_ >= interval_) {
        last_ = now;
        pending_ = false;
        return true;
    }
    return false;
}

}  // namespace rl
