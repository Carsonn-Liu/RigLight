#include "win/panel.h"

#include <dwmapi.h>
#include <wincodec.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>

#include "win/messages.h"
#include "win/text.h"

namespace rl {

namespace {
const wchar_t* kPanelClass = L"RigLightPanel";

D2D1_COLOR_F hex(uint32_t rgb, float a = 1.0f) {
    return D2D1::ColorF(((rgb >> 16) & 0xFF) / 255.0f, ((rgb >> 8) & 0xFF) / 255.0f, (rgb & 0xFF) / 255.0f, a);
}
D2D1_COLOR_F rgbColor(Rgb c, float a = 1.0f) { return D2D1::ColorF(c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, a); }
D2D1_COLOR_F withAlpha(D2D1_COLOR_F c, float a) { return D2D1::ColorF(c.r, c.g, c.b, c.a * a); }
D2D1_COLOR_F mix(D2D1_COLOR_F a, D2D1_COLOR_F b, float t) {
    return D2D1::ColorF(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, 1.0f);
}
D2D1_RECT_F toD2D(const RectF& r) { return D2D1::RectF(r.x, r.y, r.x + r.w, r.y + r.h); }
D2D1_POINT_2F center(const RectF& r) { return D2D1::Point2F(r.x + r.w / 2, r.y + r.h / 2); }
RectF inset(const RectF& r, float d) { return {r.x + d, r.y + d, r.w - 2 * d, r.h - 2 * d}; }

template <class T>
void release(T*& p) {
    if (p) p->Release();
    p = nullptr;
}

// Windows accent color (AccentColor is 0xAABBGGRR); lightened for dark mode like Windows 11.
D2D1_COLOR_F accentColor(bool light) {
    DWORD v = 0, size = sizeof v;
    D2D1_COLOR_F c = light ? hex(0x005FB8) : hex(0x4CC2FF);
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\DWM", L"AccentColor", RRF_RT_REG_DWORD,
                     nullptr, &v, &size) == ERROR_SUCCESS) {
        const D2D1_COLOR_F sys = D2D1::ColorF((v & 0xFF) / 255.0f, ((v >> 8) & 0xFF) / 255.0f, ((v >> 16) & 0xFF) / 255.0f);
        const float mx = std::max({sys.r, sys.g, sys.b}), mn = std::min({sys.r, sys.g, sys.b});
        // A gray accent (low saturation) would make every active control look disabled.
        if (mx > 0 && (mx - mn) / mx >= 0.25f) c = light ? sys : mix(sys, hex(0xFFFFFF), 0.35f);
    }
    return c;
}
}  // namespace

bool Panel::systemUsesLightTheme() {
    DWORD light = 0, size = sizeof light;
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                 L"SystemUsesLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &size);
    return light != 0;
}

Panel::Theme Panel::theme(bool light) {
    Theme t;
    t.accent = accentColor(light);
    const float lum = 0.2126f * t.accent.r + 0.7152f * t.accent.g + 0.0722f * t.accent.b;
    t.accentText = lum > 0.55f ? hex(0x000000) : hex(0xFFFFFF);
    if (light) {
        t.bg = hex(0xF3F3F3);
        t.card = hex(0xFFFFFF);
        t.cardBorder = hex(0xE5E5E5);
        t.text = hex(0x1A1A1A);
        t.subtle = hex(0x616161);
        t.control = hex(0xF0F0F0);
        t.controlHover = hex(0xE4E4E4);
        t.border = hex(0xCFCFCF);
        t.ok = hex(0x0F7B0F);
        t.off = hex(0xB0B0B0);
    } else {
        t.bg = hex(0x1C1C1C);
        t.card = hex(0x2B2B2B);
        t.cardBorder = hex(0x353535);
        t.text = hex(0xFFFFFF);
        t.subtle = hex(0xA8A8A8);
        t.control = hex(0x3A3A3A);
        t.controlHover = hex(0x474747);
        t.border = hex(0x555555);
        t.ok = hex(0x6CCB5F);
        t.off = hex(0x6E6E6E);
    }
    return t;
}

bool Panel::initResources() {
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &factory_))) return false;
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                   reinterpret_cast<IUnknown**>(&dw_))))
        return false;
    auto fmt = [&](const wchar_t* face, DWRITE_FONT_WEIGHT w, float size, DWRITE_TEXT_ALIGNMENT align,
                   IDWriteTextFormat** out) {
        dw_->CreateTextFormat(face, nullptr, w, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"", out);
        if (*out) {
            (*out)->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            (*out)->SetTextAlignment(align);
            (*out)->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        }
    };
    fmt(L"Segoe UI Variable Display", DWRITE_FONT_WEIGHT_SEMI_BOLD, 17.0f, DWRITE_TEXT_ALIGNMENT_LEADING, &titleFmt_);
    fmt(L"Segoe UI Variable Text", DWRITE_FONT_WEIGHT_SEMI_BOLD, 12.5f, DWRITE_TEXT_ALIGNMENT_LEADING, &textFmt_);
    fmt(L"Segoe UI Variable Text", DWRITE_FONT_WEIGHT_NORMAL, 11.5f, DWRITE_TEXT_ALIGNMENT_LEADING, &smallFmt_);
    fmt(L"Segoe UI Variable Text", DWRITE_FONT_WEIGHT_NORMAL, 12.0f, DWRITE_TEXT_ALIGNMENT_TRAILING, &rightFmt_);
    fmt(L"Segoe UI Variable Text", DWRITE_FONT_WEIGHT_NORMAL, 12.5f, DWRITE_TEXT_ALIGNMENT_CENTER, &centerFmt_);
    fmt(L"Consolas", DWRITE_FONT_WEIGHT_NORMAL, 13.0f, DWRITE_TEXT_ALIGNMENT_LEADING, &monoFmt_);
    const D2D1_STROKE_STYLE_PROPERTIES dashProps = D2D1::StrokeStyleProperties(
        D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND, 10.0f,
        D2D1_DASH_STYLE_CUSTOM, 0.0f);
    const float dashes[] = {1.0f, 2.5f};
    factory_->CreateStrokeStyle(dashProps, dashes, 2, &dash_);
    return titleFmt_ && textFmt_ && smallFmt_ && rightFmt_ && centerFmt_ && monoFmt_ && dash_;
}

bool Panel::create(HINSTANCE inst, PanelCallbacks callbacks) {
    cb_ = std::move(callbacks);
    if (!initResources()) return false;
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof wc;
    wc.style = CS_DROPSHADOW;
    wc.lpfnWndProc = &Panel::wndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kPanelClass;
    RegisterClassExW(&wc);
    hwnd_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, kPanelClass, L"RigLight", WS_POPUP, 0, 0, 10, 10,
                            nullptr, nullptr, inst, this);
    if (!hwnd_) return false;
    const DWORD round = 2;  // DWMWA_WINDOW_CORNER_PREFERENCE = 33, DWMWCP_ROUND = 2 (Windows 11)
    DwmSetWindowAttribute(hwnd_, 33, &round, sizeof round);
    return true;
}

void Panel::destroy() {
    releaseTarget();
    for (IDWriteTextFormat** f : {&titleFmt_, &textFmt_, &smallFmt_, &rightFmt_, &centerFmt_, &monoFmt_}) release(*f);
    release(dash_);
    release(dw_);
    release(factory_);
    if (hwnd_) DestroyWindow(hwnd_);
    hwnd_ = nullptr;
}

float Panel::scale() const { return hwnd_ ? GetDpiForWindow(hwnd_) / 96.0f : 1.0f; }

void Panel::setModel(const PanelModel& m) {
    const bool colorChanged = !(m.state.color == state_.color);
    if (drag_ == Drag::None) {
        state_ = m.state;
        boardGain_ = m.boardGain;
        if (colorChanged) hsv_ = rgbToHsv(state_.color);
    }
    favorites_ = m.favorites;
    devices_ = m.devices;
}

void Panel::show(RECT iconRect, const PanelModel& m) {
    iconRect_ = iconRect;
    setModel(m);
    hsv_ = rgbToHsv(state_.color);
    hover_ = {};
    reposition();
    SetForegroundWindow(hwnd_);
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void Panel::reposition() {
    layout_ = panelLayout(pickerOpen_);
    HMONITOR mon = MonitorFromRect(&iconRect_, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{};
    mi.cbSize = sizeof mi;
    GetMonitorInfoW(mon, &mi);
    // Size for the monitor that holds the icon (the window may currently sit on another one).
    UINT mdpiX = 96, mdpiY = 96;
    using GetDpiForMonitorFn = HRESULT(WINAPI*)(HMONITOR, int, UINT*, UINT*);
    if (HMODULE shcore = LoadLibraryW(L"shcore.dll")) {
        if (auto fn = reinterpret_cast<GetDpiForMonitorFn>(
                reinterpret_cast<void*>(GetProcAddress(shcore, "GetDpiForMonitor"))))
            fn(mon, 0 /* MDT_EFFECTIVE_DPI */, &mdpiX, &mdpiY);
        FreeLibrary(shcore);
    }
    const float sc = mdpiX / 96.0f;
    const int w = (int)std::lround(layout_.width * sc), h = (int)std::lround(layout_.height * sc);
    const RectI r = placePanel(RectI{iconRect_.left, iconRect_.top, iconRect_.right, iconRect_.bottom},
                               RectI{mi.rcWork.left, mi.rcWork.top, mi.rcWork.right, mi.rcWork.bottom}, w, h);
    SetWindowPos(hwnd_, HWND_TOPMOST, r.left, r.top, w, h, SWP_SHOWWINDOW);
}

void Panel::update(const PanelModel& m) {
    setModel(m);
    if (visible()) InvalidateRect(hwnd_, nullptr, FALSE);
}

void Panel::hide() {
    if (hexEditing_) endHexEdit(true);
    if (drag_ != Drag::None) {
        ReleaseCapture();
        KillTimer(hwnd_, kThrottleTimerId);
        const Drag kind = drag_;
        drag_ = Drag::None;
        emitDrag(kind);  // the last dragged value always goes out
    }
    if (hwnd_ && IsWindowVisible(hwnd_)) {
        ShowWindow(hwnd_, SW_HIDE);
        lastHideMs_ = GetTickCount64();
    }
}

bool Panel::ensureTarget() {
    if (rt_) return true;
    RECT rc;
    GetClientRect(hwnd_, &rc);
    const float dpi = (float)GetDpiForWindow(hwnd_);
    const auto props = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT, D2D1::PixelFormat(), dpi, dpi);
    return SUCCEEDED(factory_->CreateHwndRenderTarget(
        props, D2D1::HwndRenderTargetProperties(hwnd_, D2D1::SizeU(rc.right, rc.bottom)), &rt_));
}

void Panel::releaseTarget() { release(rt_); }

std::wstring Panel::hintText() const {
    if (hexEditing_) return L"Type 6 hex digits \u00B7 Enter to apply \u00B7 Esc to cancel";
    if (!state_.on) return L"Lights are off \u2014 pick a color or effect to turn them on";
    if (state_.effect == Effect::Rainbow) return L"Rainbow cycles colors \u2014 pick a color for Static";
    if (!favorites_.empty()) return L"Right-click a saved color to remove it";
    return L"Click + to save the current color";
}

void Panel::paint(ID2D1RenderTarget* rt, const Theme& t) {
    const PanelLayout& L = layout_;
    const bool on = state_.on, rainbow = state_.effect == Effect::Rainbow;
    const float dim = on ? 1.0f : 0.5f;
    ID2D1SolidColorBrush* b = nullptr;
    rt->CreateSolidColorBrush(t.text, &b);
    if (!b) return;
    auto br = [&](D2D1_COLOR_F c) { b->SetColor(c); return b; };
    auto text = [&](const std::wstring& s, const RectF& r, IDWriteTextFormat* f, D2D1_COLOR_F c) {
        rt->DrawTextW(s.c_str(), (UINT32)s.size(), f, toD2D(r), br(c), D2D1_DRAW_TEXT_OPTIONS_CLIP);
    };
    auto rounded = [&](const RectF& r, float rad) { return D2D1::RoundedRect(toD2D(r), rad, rad); };
    auto card = [&](const RectF& r) {
        rt->FillRoundedRectangle(rounded(r, 8), br(t.card));
        rt->DrawRoundedRectangle(rounded(inset(r, 0.5f), 7.5f), br(t.cardBorder), 1.0f);
    };
    auto hovered = [&](PanelHit k, int i = -1) { return hover_.kind == k && (i < 0 || hover_.index == i); };
    auto circle = [&](const RectF& r, float rad) { return D2D1::Ellipse(center(r), rad, rad); };

    rt->Clear(t.bg);

    // Header: title, live status, power toggle.
    text(L"RigLight", L.title, titleFmt_, t.text);
    text(widen(panelSubtitle(state_)), L.subtitle, smallFmt_, t.subtle);
    {
        const RectF& p = L.power;
        const auto pill = rounded(p, p.h / 2);
        const bool hv = hovered(PanelHit::Power);
        if (on) {
            rt->FillRoundedRectangle(pill, br(hv ? mix(t.accent, t.text, 0.12f) : t.accent));
        } else {
            rt->FillRoundedRectangle(pill, br(hv ? t.controlHover : t.control));
            rt->DrawRoundedRectangle(rounded(inset(p, 0.5f), p.h / 2 - 0.5f), br(t.border), 1.0f);
        }
        const float kr = on ? p.h / 2 - 5 : p.h / 2 - 6;
        const float kx = on ? p.x + p.w - p.h / 2 : p.x + p.h / 2;
        rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(kx, p.y + p.h / 2), kr, kr), br(on ? t.accentText : t.subtle));
    }

    // Device chips.
    const auto items = deviceItems(devices_);
    for (size_t i = 0; i < items.size() && i < L.devices.size(); ++i) {
        const RectF& r = L.devices[i];
        rt->FillRoundedRectangle(rounded(r, r.h / 2), br(t.card));
        rt->DrawRoundedRectangle(rounded(inset(r, 0.5f), r.h / 2 - 0.5f), br(t.cardBorder), 1.0f);
        rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(r.x + 13, r.y + r.h / 2), 3.5f, 3.5f), br(items[i].ok ? t.ok : t.off));
        text(widen(items[i].label), RectF{r.x + 22, r.y, r.w - 24, r.h}, smallFmt_, items[i].ok ? t.text : t.subtle);
    }

    // Effect card: segmented control.
    card(L.effectCard);
    text(L"Effect", L.effectLabel, textFmt_, t.text);
    {
        const RectF all{L.effects[0].x, L.effects[0].y, L.effects[2].x + L.effects[2].w - L.effects[0].x, L.effects[0].h};
        rt->FillRoundedRectangle(rounded(all, 6), br(t.control));
        const wchar_t* names[3] = {L"Static", L"Breathing", L"Rainbow"};
        for (int i = 0; i < 3; ++i) {
            const RectF seg = inset(L.effects[i], 3);
            const bool active = (int)state_.effect == i;
            if (active) rt->FillRoundedRectangle(rounded(seg, 4), br(withAlpha(t.accent, dim)));
            else if (hovered(PanelHit::Effect, i)) rt->FillRoundedRectangle(rounded(seg, 4), br(t.controlHover));
            text(names[i], L.effects[i], centerFmt_, active ? t.accentText : t.text);
        }
    }

    // Color card: presets, saved colors, optional picker.
    card(L.colorCard);
    text(L"Color", L.colorLabel, textFmt_, t.text);
    text(rainbow ? L"cycling" : L"#" + widen(colorHex(state_.color)),
         RectF{L.colorLabel.x + 44, L.colorLabel.y, 100, L.colorLabel.h}, monoFmt_, t.subtle);
    {
        const RectF& r = L.pickerToggle;
        rt->FillRoundedRectangle(rounded(r, r.h / 2),
                                 br(pickerOpen_ ? withAlpha(t.accent, 0.25f) : hovered(PanelHit::PickerToggle) ? t.controlHover : t.control));
        text(pickerOpen_ ? L"Custom \u25B4" : L"Custom \u25BE", r, centerFmt_, t.text);
    }
    const float colorAlpha = (rainbow ? 0.4f : 1.0f) * dim;
    const int sel = rainbow ? -2 : swatchIndexOf(state_.color);
    auto colorDot = [&](const RectF& r, Rgb c, bool selected, bool hv) {
        const float rad = r.w / 2;
        rt->FillEllipse(circle(r, rad - 2), br(rgbColor(c, colorAlpha)));
        rt->DrawEllipse(circle(r, rad - 2), br(withAlpha(t.text, 0.18f)), 1.0f);
        if (selected) rt->DrawEllipse(circle(r, rad + 1.5f), br(t.accent), 2.0f);
        else if (hv) rt->DrawEllipse(circle(r, rad + 1.0f), br(t.border), 1.5f);
    };
    for (int i = 0; i < 8; ++i) colorDot(L.swatches[i], kSwatches[i], sel == i, hovered(PanelHit::Swatch, i));
    for (int i = 0; i < kFavoriteSlots; ++i) {
        const RectF& r = L.favorites[i];
        if (i < (int)favorites_.size()) {
            colorDot(r, favorites_[i], !rainbow && sel < 0 && favorites_[i] == state_.color, hovered(PanelHit::Favorite, i));
        } else {
            rt->DrawEllipse(circle(r, r.w / 2 - 2), br(t.border), 1.2f, dash_);
        }
    }
    {
        const RectF& r = L.addFavorite;
        const bool saved = std::find(favorites_.begin(), favorites_.end(), state_.color) != favorites_.end();
        const bool enabled = !rainbow && !saved;
        rt->FillEllipse(circle(r, r.w / 2 - 2), br(enabled && hovered(PanelHit::AddFavorite) ? t.controlHover : t.control));
        text(L"+", RectF{r.x, r.y - 1, r.w, r.h}, centerFmt_, enabled ? t.text : t.off);
    }
    if (pickerOpen_) {
        // Saturation/value square: hue fill, white fade left->right, black fade top->bottom.
        const RectF& sv = L.satVal;
        const auto svR = rounded(sv, 6);
        rt->FillRoundedRectangle(svR, br(rgbColor(hsvToRgb({hsv_.h, 1, 1}))));
        auto gradient = [&](D2D1_COLOR_F c0, D2D1_COLOR_F c1, D2D1_POINT_2F p0, D2D1_POINT_2F p1) {
            const D2D1_GRADIENT_STOP stops[2] = {{0.0f, c0}, {1.0f, c1}};
            ID2D1GradientStopCollection* coll = nullptr;
            ID2D1LinearGradientBrush* g = nullptr;
            rt->CreateGradientStopCollection(stops, 2, &coll);
            if (coll) rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(p0, p1), coll, &g);
            if (g) rt->FillRoundedRectangle(svR, g);
            release(g);
            release(coll);
        };
        gradient(hex(0xFFFFFF, 1), hex(0xFFFFFF, 0), D2D1::Point2F(sv.x, 0), D2D1::Point2F(sv.x + sv.w, 0));
        gradient(hex(0x000000, 0), hex(0x000000, 1), D2D1::Point2F(0, sv.y), D2D1::Point2F(0, sv.y + sv.h));
        const D2D1_POINT_2F m = D2D1::Point2F(sv.x + hsv_.s * sv.w, sv.y + (1 - hsv_.v) * sv.h);
        rt->DrawEllipse(D2D1::Ellipse(m, 7, 7), br(hex(0x000000, 0.5f)), 3.0f);
        rt->DrawEllipse(D2D1::Ellipse(m, 7, 7), br(hex(0xFFFFFF)), 2.0f);

        // Hue bar.
        const RectF& hb = L.hue;
        D2D1_GRADIENT_STOP stops[7];
        for (int i = 0; i < 7; ++i) stops[i] = {i / 6.0f, rgbColor(hsvToRgb({i * 60.0f, 1, 1}))};
        ID2D1GradientStopCollection* coll = nullptr;
        ID2D1LinearGradientBrush* g = nullptr;
        rt->CreateGradientStopCollection(stops, 7, &coll);
        if (coll)
            rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(hb.x, 0), D2D1::Point2F(hb.x + hb.w, 0)),
                                          coll, &g);
        if (g) rt->FillRoundedRectangle(rounded(hb, hb.h / 2), g);
        release(g);
        release(coll);
        const D2D1_POINT_2F hm = D2D1::Point2F(hb.x + hsv_.h / 360.0f * hb.w, hb.y + hb.h / 2);
        rt->FillEllipse(D2D1::Ellipse(hm, 8, 8), br(rgbColor(hsvToRgb({hsv_.h, 1, 1}))));
        rt->DrawEllipse(D2D1::Ellipse(hm, 8, 8), br(hex(0xFFFFFF)), 2.0f);

        // Hex box and preview.
        const RectF& hx = L.hexBox;
        rt->FillRoundedRectangle(rounded(hx, 5), br(hexEditing_ ? t.card : hovered(PanelHit::HexBox) ? t.controlHover : t.control));
        rt->DrawRoundedRectangle(rounded(inset(hx, 0.5f), 4.5f), br(hexEditing_ ? t.accent : t.border), hexEditing_ ? 1.5f : 1.0f);
        const std::wstring shown = L"# " + widen(hexEditing_ ? hexBuf_ : colorHex(state_.color));
        const RectF tr{hx.x + 10, hx.y, hx.w - 14, hx.h};
        text(shown, tr, monoFmt_, t.text);
        if (hexEditing_) {
            IDWriteTextLayout* tl = nullptr;
            dw_->CreateTextLayout(shown.c_str(), (UINT32)shown.size(), monoFmt_, 1000, tr.h, &tl);
            if (tl) {
                DWRITE_TEXT_METRICS tm{};
                tl->GetMetrics(&tm);
                const float cx = tr.x + tm.widthIncludingTrailingWhitespace + 1;
                rt->DrawLine(D2D1::Point2F(cx, hx.y + 7), D2D1::Point2F(cx, hx.y + hx.h - 7), br(t.accent), 1.5f);
                tl->Release();
            }
        }
        text(L"HEX", RectF{hx.x + hx.w + 10, hx.y, 40, hx.h}, smallFmt_, t.subtle);
        const RectF& pv = L.preview;
        rt->FillRoundedRectangle(rounded(pv, 6), br(rgbColor(state_.color)));
        rt->DrawRoundedRectangle(rounded(inset(pv, 0.5f), 5.5f), br(withAlpha(t.text, 0.18f)), 1.0f);
    }

    // Levels card: brightness and board/fans/GPU balance.
    card(L.levelCard);
    auto slider = [&](const RectF& track, int pct, bool hv, bool active) {
        const float kx = sliderKnobX(track, pct), cy = track.y + track.h / 2;
        rt->FillRoundedRectangle(rounded(track, track.h / 2), br(t.border));
        rt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(track.x, track.y, kx, track.y + track.h), track.h / 2, track.h / 2),
                                 br(withAlpha(t.accent, dim)));
        rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(kx, cy), 10, 10), br(t.control));
        rt->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(kx, cy), 10, 10), br(t.cardBorder), 1.0f);
        const float inner = active ? 5.0f : hv ? 6.5f : 5.5f;
        rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(kx, cy), inner, inner), br(withAlpha(t.accent, dim)));
    };
    const int pct = clampBrightness(state_.brightness);
    text(L"Brightness", L.brightnessLabel, textFmt_, t.text);
    text(std::to_wstring(pct) + L"%", L.brightnessLabel, rightFmt_, t.subtle);
    slider(L.brightnessTrack, pct, hovered(PanelHit::Brightness), drag_ == Drag::Brightness);
    text(L"Board \u00B7 Fans \u00B7 GPU vs RAM", L.balanceLabel, textFmt_, t.text);
    text(std::to_wstring(clampBrightness(boardGain_)) + L"%", L.balanceLabel, rightFmt_, t.subtle);
    slider(L.balanceTrack, boardGain_, hovered(PanelHit::Balance), drag_ == Drag::Balance);

    text(hintText(), L.hint, smallFmt_, t.subtle);
    b->Release();
}

void Panel::paintWindow() {
    if (!ensureTarget()) return;
    rt_->BeginDraw();
    paint(rt_, theme(systemUsesLightTheme()));
    if (rt_->EndDraw() == D2DERR_RECREATE_TARGET) releaseTarget();
}

void Panel::emitState() {
    if (cb_.onState) cb_.onState(state_);
}

void Panel::emitDrag(Drag kind) {
    if (kind == Drag::Balance) {
        if (cb_.onBoardGain) cb_.onBoardGain(boardGain_);
    } else if (kind != Drag::None) {
        emitState();
    }
}

void Panel::setColor(Rgb c) {
    state_.color = c;
    if (state_.effect == Effect::Rainbow) state_.effect = Effect::Static;
    state_.on = true;
}

void Panel::setBrightness(int pct) {
    state_.brightness = clampBrightness(pct);
    state_.on = true;
}

void Panel::setBalance(int pct) {
    pct = clampBrightness(pct);
    if (pct == boardGain_) return;
    boardGain_ = pct;
    if (cb_.onBoardGain) cb_.onBoardGain(boardGain_);
}

void Panel::togglePicker() {
    if (hexEditing_) endHexEdit(true);
    pickerOpen_ = !pickerOpen_;
    hsv_ = rgbToHsv(state_.color);
    releaseTarget();
    reposition();
}

void Panel::beginHexEdit() {
    hexEditing_ = true;
    hexBuf_.clear();
}

void Panel::endHexEdit(bool commit) {
    if (!hexEditing_) return;
    hexEditing_ = false;
    if (commit) {
        if (auto c = parseColorHex(hexBuf_)) {
            setColor(*c);
            hsv_ = rgbToHsv(*c);
            emitState();
        }
    }
    hexBuf_.clear();
}

void Panel::press(float x, float y) {
    const PanelHitResult h = panelHitTest(layout_, x, y, (int)favorites_.size());
    if (hexEditing_ && h.kind != PanelHit::HexBox) endHexEdit(true);
    switch (h.kind) {
        case PanelHit::Power:
            state_.on = !state_.on;
            emitState();
            break;
        case PanelHit::Effect:
            state_.effect = (Effect)h.index;
            state_.on = true;
            emitState();
            break;
        case PanelHit::Swatch:
            setColor(kSwatches[h.index]);
            hsv_ = rgbToHsv(state_.color);
            emitState();
            break;
        case PanelHit::Favorite:
            setColor(favorites_[h.index]);
            hsv_ = rgbToHsv(state_.color);
            emitState();
            break;
        case PanelHit::AddFavorite:
            if (state_.effect == Effect::Rainbow) return;
            favorites_ = addFavorite(favorites_, state_.color);
            if (cb_.onFavorites) cb_.onFavorites(favorites_);
            break;
        case PanelHit::PickerToggle:
            togglePicker();
            break;
        case PanelHit::HexBox:
            if (!hexEditing_) beginHexEdit();
            break;
        case PanelHit::SatVal:
        case PanelHit::Hue:
        case PanelHit::Brightness:
        case PanelHit::Balance:
            drag_ = h.kind == PanelHit::SatVal ? Drag::SatVal
                    : h.kind == PanelHit::Hue  ? Drag::Hue
                    : h.kind == PanelHit::Balance ? Drag::Balance
                                                  : Drag::Brightness;
            SetCapture(hwnd_);
            dragTo(x, y, false);
            return;
        case PanelHit::None:
            break;
    }
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void Panel::rightClick(float x, float y) {
    const PanelHitResult h = panelHitTest(layout_, x, y, (int)favorites_.size());
    if (h.kind != PanelHit::Favorite) return;
    favorites_ = removeFavorite(favorites_, (size_t)h.index);
    if (cb_.onFavorites) cb_.onFavorites(favorites_);
    hover_ = {};
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void Panel::dragTo(float x, float y, bool final) {
    switch (drag_) {
        case Drag::Brightness:
            setBrightness(sliderValueAt(layout_.brightnessTrack, x));
            break;
        case Drag::Balance:
            boardGain_ = sliderValueAt(layout_.balanceTrack, x);
            break;
        case Drag::SatVal:
            satValAt(layout_.satVal, x, y, hsv_.s, hsv_.v);
            setColor(hsvToRgb(hsv_));
            break;
        case Drag::Hue:
            hsv_.h = hueAt(layout_.hue, x);
            if (hsv_.s == 0) hsv_.s = 1, hsv_.v = std::max(hsv_.v, 0.5f);  // a gray has no visible hue
            setColor(hsvToRgb(hsv_));
            break;
        case Drag::None:
            return;
    }
    if (final || throttle_.request(GetTickCount64())) emitDrag(drag_);
    else SetTimer(hwnd_, kThrottleTimerId, 15, nullptr);
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void Panel::wheel(float x, float y, int delta) {
    const int step = delta > 0 ? 5 : -5;
    const PanelHitResult h = panelHitTest(layout_, x, y, (int)favorites_.size());
    if (h.kind == PanelHit::Balance) {
        setBalance(boardGain_ + step);
    } else if (h.kind == PanelHit::Hue && pickerOpen_) {
        hsv_.h = std::fmod(hsv_.h + (delta > 0 ? 5.0f : 355.0f), 360.0f);
        if (hsv_.s == 0) hsv_.s = 1, hsv_.v = std::max(hsv_.v, 0.5f);
        setColor(hsvToRgb(hsv_));
        emitState();
    } else {
        setBrightness(state_.brightness + step);
        emitState();
    }
    InvalidateRect(hwnd_, nullptr, FALSE);
}

bool Panel::key(WPARAM vk) {
    if (hexEditing_) {
        if (vk == VK_ESCAPE) endHexEdit(false);
        else if (vk == VK_RETURN) endHexEdit(true);
        else if (vk == VK_BACK) hexBuf_ = backspaceHexInput(hexBuf_);
        else return false;
        InvalidateRect(hwnd_, nullptr, FALSE);
        return true;
    }
    switch (vk) {
        case VK_ESCAPE:
            hide();
            return true;
        case VK_LEFT:
        case VK_DOWN:
            setBrightness(state_.brightness - 5);
            break;
        case VK_RIGHT:
        case VK_UP:
            setBrightness(state_.brightness + 5);
            break;
        case VK_SPACE:
            state_.on = !state_.on;
            break;
        default:
            return false;
    }
    emitState();
    InvalidateRect(hwnd_, nullptr, FALSE);
    return true;
}

bool Panel::typeChar(wchar_t ch) {
    if (!hexEditing_ || ch > 0x7F) return false;
    hexBuf_ = appendHexInput(hexBuf_, (char)ch);
    InvalidateRect(hwnd_, nullptr, FALSE);
    return true;
}

void Panel::setHover(PanelHitResult h) {
    if (h.kind == hover_.kind && h.index == hover_.index) return;
    hover_ = h;
    InvalidateRect(hwnd_, nullptr, FALSE);
}

LRESULT CALLBACK Panel::wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)cs->lpCreateParams);
        reinterpret_cast<Panel*>(cs->lpCreateParams)->hwnd_ = hwnd;
    }
    auto* self = reinterpret_cast<Panel*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    return self ? self->handle(msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT Panel::handle(UINT msg, WPARAM wp, LPARAM lp) {
    const float sc = scale();
    const float mx = GET_X_LPARAM(lp) / sc, my = GET_Y_LPARAM(lp) / sc;
    switch (msg) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            BeginPaint(hwnd_, &ps);
            paintWindow();
            EndPaint(hwnd_, &ps);
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_SIZE:
            if (rt_) rt_->Resize(D2D1::SizeU(LOWORD(lp), HIWORD(lp)));
            return 0;
        case WM_DPICHANGED:
            releaseTarget();
            return 0;
        case WM_SETTINGCHANGE:  // light/dark theme or accent changed
            InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;
        case WM_ACTIVATE:
            if (LOWORD(wp) == WA_INACTIVE) hide();
            return 0;
        case WM_KEYDOWN:
            if (key(wp)) return 0;
            break;
        case WM_CHAR:
            if (typeChar((wchar_t)wp)) return 0;
            break;
        case WM_SETCURSOR:
            if (LOWORD(lp) == HTCLIENT) {
                SetCursor(LoadCursorW(nullptr, hover_.kind == PanelHit::None ? IDC_ARROW
                                                   : hover_.kind == PanelHit::HexBox ? IDC_IBEAM
                                                                                     : IDC_HAND));
                return TRUE;
            }
            break;
        case WM_LBUTTONDOWN:
            press(mx, my);
            return 0;
        case WM_RBUTTONUP:
            rightClick(mx, my);
            return 0;
        case WM_MOUSEMOVE:
            if (!tracking_) {
                TRACKMOUSEEVENT tme{sizeof tme, TME_LEAVE, hwnd_, 0};
                tracking_ = TrackMouseEvent(&tme) != FALSE;
            }
            if (drag_ != Drag::None) dragTo(mx, my, false);
            else setHover(panelHitTest(layout_, mx, my, (int)favorites_.size()));
            return 0;
        case WM_MOUSELEAVE:
            tracking_ = false;
            setHover({});
            return 0;
        case WM_MOUSEWHEEL: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            ScreenToClient(hwnd_, &pt);
            wheel(pt.x / sc, pt.y / sc, GET_WHEEL_DELTA_WPARAM(wp));
            return 0;
        }
        case WM_LBUTTONUP:
            if (drag_ != Drag::None) {
                ReleaseCapture();
                KillTimer(hwnd_, kThrottleTimerId);
                dragTo(mx, my, true);
                drag_ = Drag::None;
                InvalidateRect(hwnd_, nullptr, FALSE);
            }
            return 0;
        case WM_CAPTURECHANGED:
            if (drag_ != Drag::None && (HWND)lp != hwnd_) {
                KillTimer(hwnd_, kThrottleTimerId);
                drag_ = Drag::None;
            }
            return 0;
        case WM_TIMER:
            if (wp == kThrottleTimerId && throttle_.flushDue(GetTickCount64())) {
                KillTimer(hwnd_, kThrottleTimerId);
                emitDrag(drag_);
            }
            return 0;
    }
    return DefWindowProcW(hwnd_, msg, wp, lp);
}

bool Panel::snapshot(const std::wstring& pngPath, const PanelModel& m, bool pickerOpen, bool lightTheme) {
    Panel p;
    if (!p.initResources()) return false;
    p.pickerOpen_ = pickerOpen;
    p.layout_ = panelLayout(pickerOpen);
    p.setModel(m);
    p.hsv_ = rgbToHsv(p.state_.color);
    const float k = 2.0f;
    const UINT w = (UINT)std::lround(p.layout_.width * k), h = (UINT)std::lround(p.layout_.height * k);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    IWICImagingFactory* wic = nullptr;
    IWICBitmap* bmp = nullptr;
    ID2D1RenderTarget* rt = nullptr;
    IWICStream* stream = nullptr;
    IWICBitmapEncoder* enc = nullptr;
    IWICBitmapFrameEncode* frame = nullptr;
    bool ok = SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))) &&
              SUCCEEDED(wic->CreateBitmap(w, h, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &bmp));
    if (ok) {
        const auto props = D2D1::RenderTargetProperties(
            D2D1_RENDER_TARGET_TYPE_DEFAULT, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
            96.0f * k, 96.0f * k);
        ok = SUCCEEDED(p.factory_->CreateWicBitmapRenderTarget(bmp, props, &rt));
    }
    if (ok) {
        rt->BeginDraw();
        p.paint(rt, theme(lightTheme));
        ok = SUCCEEDED(rt->EndDraw());
    }
    if (ok) {
        WICPixelFormatGUID fmt = GUID_WICPixelFormat32bppPBGRA;
        ok = SUCCEEDED(wic->CreateStream(&stream)) &&
             SUCCEEDED(stream->InitializeFromFilename(pngPath.c_str(), GENERIC_WRITE)) &&
             SUCCEEDED(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &enc)) &&
             SUCCEEDED(enc->Initialize(stream, WICBitmapEncoderNoCache)) &&
             SUCCEEDED(enc->CreateNewFrame(&frame, nullptr)) && SUCCEEDED(frame->Initialize(nullptr)) &&
             SUCCEEDED(frame->SetSize(w, h)) && SUCCEEDED(frame->SetPixelFormat(&fmt)) &&
             SUCCEEDED(frame->WriteSource(bmp, nullptr)) && SUCCEEDED(frame->Commit()) && SUCCEEDED(enc->Commit());
    }
    release(frame);
    release(enc);
    release(stream);
    release(rt);
    release(bmp);
    release(wic);
    p.destroy();
    CoUninitialize();
    return ok;
}

}  // namespace rl
