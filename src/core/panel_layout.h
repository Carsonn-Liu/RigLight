#pragma once
#include <array>
#include <cstdint>

#include "core/light_state.h"
#include "core/settings.h"

namespace rl {

struct RectF {
    float x = 0, y = 0, w = 0, h = 0;
    bool contains(float px, float py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};

enum class PanelHit {
    None, Power, Effect, Swatch, Favorite, AddFavorite, PickerToggle, SatVal, Hue, HexBox, Brightness, Balance
};
struct PanelHitResult {
    PanelHit kind = PanelHit::None;
    int index = -1;
};

inline constexpr int kFavoriteSlots = (int)kMaxFavorites;

// All values in DIPs (96 dpi units). Sections sit on rounded cards: effect, color (with an
// optional inline picker) and levels (brightness + board/RAM balance).
struct PanelLayout {
    float width = 0, height = 0;
    bool pickerOpen = false;
    RectF title, subtitle, power;
    std::array<RectF, 4> devices;  // Board, Fans, RAM, GPU status chips
    RectF effectCard, effectLabel;
    std::array<RectF, 3> effects;  // Static, Breathing, Rainbow
    RectF colorCard, colorLabel, pickerToggle;
    std::array<RectF, 8> swatches;
    std::array<RectF, kFavoriteSlots> favorites;
    RectF addFavorite;
    RectF satVal, hue, hexBox, preview;  // zero-sized while the picker is closed
    RectF levelCard, brightnessLabel, brightness, brightnessTrack, balanceLabel, balance, balanceTrack;
    RectF hint;
};

inline constexpr std::array<Rgb, 8> kSwatches{{
    {0xFF, 0x00, 0x00},  // red
    {0xFF, 0x33, 0x00},  // scarlet
    {0xFF, 0x6A, 0x00},  // orange
    {0xFF, 0xB0, 0x00},  // amber
    {0xFF, 0xFF, 0x00},  // yellow
    {0x40, 0xFF, 0x00},  // lime
    {0x00, 0xFF, 0x00},  // green
    {0x00, 0x00, 0xFF},  // pure blue
}};

PanelLayout panelLayout(bool pickerOpen = false);
// favoriteCount: how many favorite slots hold a color (empty slots are not clickable).
PanelHitResult panelHitTest(const PanelLayout& l, float x, float y, int favoriteCount);
int sliderValueAt(const RectF& track, float x);  // 5..100
float sliderKnobX(const RectF& track, int pct);
float hueAt(const RectF& bar, float x);                              // 0..360
void satValAt(const RectF& square, float x, float y, float& s, float& v);  // 0..1 each
int swatchIndexOf(Rgb c);  // -1 if not a preset

// Clicking the tray icon while the panel is open deactivates (hides) the panel before the
// click arrives; a click that soon after a hide must not reopen it.
bool shouldOpenPanelOnTrayClick(bool panelVisible, uint64_t lastHideMs, uint64_t nowMs);

struct RectI {
    int left = 0, top = 0, right = 0, bottom = 0;
};
// Places a w x h panel next to the tray icon inside the monitor work area (12 px margin).
RectI placePanel(RectI icon, RectI work, int w, int h);

// Rate-limits device writes while dragging; the last requested value is always flushed.
class ApplyThrottle {
public:
    explicit ApplyThrottle(uint32_t intervalMs) : interval_(intervalMs) {}
    bool request(uint64_t nowMs);   // true: apply now; false: marked pending
    bool flushDue(uint64_t nowMs);  // true: apply the pending value now
    bool pending() const { return pending_; }

private:
    uint32_t interval_;
    uint64_t last_ = 0;
    bool any_ = false;
    bool pending_ = false;
};

}  // namespace rl