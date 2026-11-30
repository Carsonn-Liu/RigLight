#pragma once
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>

#include <functional>
#include <string>
#include <vector>

#include "core/color.h"
#include "core/light_state.h"
#include "core/panel_layout.h"
#include "core/settings.h"
#include "core/status.h"

namespace rl {

struct PanelModel {
    LightState state;
    int boardGain = kDefaultBoardGainPct;
    std::vector<Rgb> favorites;
    DeviceStatus devices;
};

struct PanelCallbacks {
    std::function<void(const LightState&)> onState;
    std::function<void(int)> onBoardGain;
    std::function<void(const std::vector<Rgb>&)> onFavorites;
};

class Panel {
public:
    bool create(HINSTANCE inst, PanelCallbacks callbacks);
    void show(RECT iconRect, const PanelModel& m);
    void update(const PanelModel& m);  // repaints if visible
    void hide();
    bool visible() const { return hwnd_ && IsWindowVisible(hwnd_); }
    uint64_t lastHideMs() const { return lastHideMs_; }
    void destroy();
    // Renders the panel off-screen (2x scale) to a PNG, for checking the design without a tray.
    static bool snapshot(const std::wstring& pngPath, const PanelModel& m, bool pickerOpen, bool lightTheme);

private:
    struct Theme {
        D2D1_COLOR_F bg, card, cardBorder, text, subtle, control, controlHover, border, accent, accentText, ok, off;
    };
    enum class Drag { None, Brightness, Balance, SatVal, Hue };

    static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    LRESULT handle(UINT msg, WPARAM wp, LPARAM lp);
    bool initResources();
    void setModel(const PanelModel& m);
    void reposition();
    void paint(ID2D1RenderTarget* rt, const Theme& t);
    void paintWindow();
    void press(float x, float y);
    void rightClick(float x, float y);
    void dragTo(float x, float y, bool final);
    void wheel(float x, float y, int delta);
    bool key(WPARAM vk);
    bool typeChar(wchar_t ch);
    void setColor(Rgb c);
    void setBrightness(int pct);
    void setBalance(int pct);
    void togglePicker();
    void beginHexEdit();
    void endHexEdit(bool commit);
    void emitState();
    void emitDrag(Drag kind);  // sends the value being dragged (state or balance)
    void setHover(PanelHitResult h);
    float scale() const;
    bool ensureTarget();
    void releaseTarget();
    std::wstring hintText() const;
    static Theme theme(bool light);
    static bool systemUsesLightTheme();

    HWND hwnd_ = nullptr;
    PanelCallbacks cb_;
    bool pickerOpen_ = false;
    PanelLayout layout_ = panelLayout(false);
    LightState state_;
    int boardGain_ = kDefaultBoardGainPct;
    std::vector<Rgb> favorites_;
    DeviceStatus devices_;
    Hsv hsv_;
    Drag drag_ = Drag::None;
    PanelHitResult hover_;
    bool tracking_ = false;
    bool hexEditing_ = false;
    std::string hexBuf_;
    RECT iconRect_{};
    uint64_t lastHideMs_ = 0;
    ApplyThrottle throttle_{40};
    ID2D1Factory* factory_ = nullptr;
    ID2D1HwndRenderTarget* rt_ = nullptr;
    ID2D1StrokeStyle* dash_ = nullptr;
    IDWriteFactory* dw_ = nullptr;
    IDWriteTextFormat* titleFmt_ = nullptr;
    IDWriteTextFormat* textFmt_ = nullptr;
    IDWriteTextFormat* smallFmt_ = nullptr;
    IDWriteTextFormat* rightFmt_ = nullptr;
    IDWriteTextFormat* centerFmt_ = nullptr;
    IDWriteTextFormat* monoFmt_ = nullptr;
};

}  // namespace rl
