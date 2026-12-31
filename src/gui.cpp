// =============================================================================
//  gui.cpp - Project OW AIM ASSIST - fully custom control window (GDI+) - v3.2
// -----------------------------------------------------------------------------
//  * WS_POPUP window (no system frame) + integrated title bar (drag / minimize / close)
//  * every element is drawn by hand (cards, buttons, switches, sliders, lists)
//    anti-aliased rounded/chamfered shapes via GDI+ + double-buffer (no flicker).
//  * two themes: JINX (electric cyan / violet / magenta) and AKALI (dark emerald / crimson)
//  * same features as before (no changes to the aim logic):
//      - AIM ON/OFF (F8) · EXIT (F7) · FOV circle (F6) · Angle mode
//      - 6 sliders: FOV / Smoothing / Max step / Jitter / Mouse scale / Poll rate
//      - TARGET PRIORITY (3 modes) - PROFILE per hero + search + auto tracking
//      - Save now - Reload (F9) - Reset profile - auto-save - INSERT show/hide
//  * every status/log/message string and config.ini key name matches the previous version.
// =============================================================================

#include "gui.hpp"
#include "heroes.hpp"
#include "logger.hpp"
#include "verifier.hpp"

#include <gdiplus.h>
#include <dwmapi.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cwctype>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include <fstream>

using namespace Gdiplus;   // only in this file - never leaks to other units

namespace {

// ============================================================ Design tokens
constexpr int kW       = 600;      // client width (fixed)
constexpr int kH       = 800;      // client height (fixed)
constexpr int kM       = 16;       // outer margin (spacing-16)
constexpr int kTitleH  = 52;       // integrated title bar height

constexpr int kPopRows = 7;        // visible rows in the profile list
constexpr int kRowH    = 30;       // row height
constexpr int kThumbPadL = 12;     // slider thumb: left inset (thumb center = row.left + 12)
constexpr int kThumbPadR = 13;     // right inset (thumb center = row.right - 13) - same as drawTuning

// System cursors (the project is built without UNICODE, so MAKEINTRESOURCEW is used explicitly)
const wchar_t* const kCurArrow = MAKEINTRESOURCEW(32512);   // IDC_ARROW
const wchar_t* const kCurIBeam = MAKEINTRESOURCEW(32513);   // IDC_IBEAM
const wchar_t* const kCurHand  = MAKEINTRESOURCEW(32649);   // IDC_HAND

// DWM attributes (constants from winuser/dwmapi - avoids depending on a specific SDK version)
constexpr DWORD kDwmwaDarkMode    = 20;   // DWMWA_USE_IMMERSIVE_DARK_MODE
constexpr DWORD kDwmwaCornerPref  = 33;   // DWMWA_WINDOW_CORNER_PREFERENCE
constexpr DWORD kDwmCornerRound   = 2;    // DWMWCP_ROUND

// ============================================================ Hit ids
enum HitId : int {
    H_NONE = 0,
    H_POPUP,
    H_CLOSE,
    H_MIN,
    H_STYLE_JINX,
    H_STYLE_AKALI,
    H_AIM,
    H_EXIT,
    H_TG_OVERLAY,
    H_TG_ANGLE,
    H_TG_VIS,
    H_SEG_0,
    H_SEG_1,
    H_SEG_2,
    H_PROFILE,
    H_SAVE,
    H_RELOAD,
    H_DEFAULTS,
    H_SL_BASE = 100,   // H_SL_BASE + slider index (0..5)

    // ---- v4: pages / sidebar ----
    H_PAGE_BASE = 200, // H_PAGE_BASE + page index (0..4)
    // ---- v4: presets ----
    H_PRESET_BASE = 220, // H_PRESET_BASE + preset index
    // ---- v4: profile tools ----
    H_EXPORT = 240,
    H_IMPORT = 241,
    H_QUICK_PROFILE = 242,
    H_VERIFY = 243,
    H_ACCENT_BASE = 260, // H_ACCENT_BASE + accent index
};

// ============================================================ v4 pages
enum PageId : int { PG_AIM = 0, PG_TUNING = 1, PG_PROFILES = 2, PG_HEALTH = 3, PG_ABOUT = 4, PG_COUNT = 5 };
const wchar_t* const kPageNames[PG_COUNT] = { L"AIM", L"TUNING", L"PROFILES", L"HEALTH", L"ABOUT" };
const wchar_t* const kPageIcons[PG_COUNT] = { L"\u25CE", L"\u2699", L"\u25A6", L"\u2665", L"i" };

// ============================================================ v4 presets
struct PresetDef {
    const wchar_t* name;
    const wchar_t* hint;
    float fov, smooth, step, jitter, px, angle;
    int   target;
};
const PresetDef kPresets[4] = {
    { L"Sniper",  L"low FOV, slow",   3.5f, 0.07f, 3.0f, 0.5f, 0.30f, 1.5f, 0 },
    { L"Tracker", L"wider FOV, fast", 8.0f, 0.22f, 6.0f, 0.8f, 0.45f, 3.0f, 0 },
    { L"Tank",    L"lowest HP",       6.0f, 0.15f, 5.0f, 0.7f, 0.40f, 2.5f, 2 },
    { L"Support", L"closest dist",    5.0f, 0.18f, 5.0f, 0.7f, 0.40f, 2.5f, 1 },
};

// ============================================================ v4 theme accents
struct AccentDef { const wchar_t* name; UINT col; };
const AccentDef kAccents[6] = {
    { L"Cyan",   0x00E5FF }, { L"Violet", 0xB04DFF }, { L"Magenta", 0xFF007F },
    { L"Emerald",0x00FF88 }, { L"Amber",  0xFFB020 }, { L"Crimson", 0xFF3B6B },
};

// ============================================================ v4 toast helper
inline std::wstring& toastText(std::wstring& v) { return v; }

// ============================================================ v4 page icons (drawn, no font needed)

// ============================================================ Themes
//  "Metal / Graffiti" look (matches the reference designs):
//    JINX : electric cyan (#00E5FF) -> acid violet (#B04DFF) -> hot magenta (#FF007F)
//    AKALI: neon emerald (#00FF88) -> teal (#00E5FF) + deep crimson (#B8141F)
//  All surfaces are chamfered metal plates + double frame + subtle noise.
struct Theme {
    UINT bg0, bg1;                       // window background
    UINT rim, rimHi, rimLo;              // metal frame (outer / highlight / shadow)
    UINT panelTop, panelBot;             // plate fill (vertical gradient)
    UINT panelHotTop, panelHotBot;       // hover / raised plate
    UINT groove, grooveHi;               // slider groove
    UINT text, textDim, muted;
    UINT accent, accent2, accent3;
    UINT danger, ok;
    UINT exitTop, exitBot, exitRim, exitInk;
    bool aimFilled;                      // true = horizontal fill (JINX 3 stops) - AKALI vertical
    UINT aimA, aimB, aimC, aimInk, aimInkDim;
    const wchar_t* key;                  // theme name in the theme switch
    const wchar_t* glyph;                // kanji (AKALI only - drawn when the font exists)
};

const Theme kThemes[2] = {
    {   // JINX - electric cyan #00E5FF - acid violet #B04DFF - hot magenta #FF007F
        0x070A16, 0x0C0F22,
        0x2B3352, 0x9DB2E8, 0x06070E,
        0x141A2E, 0x0C1020,
        0x1A2240, 0x10162B,
        0x070A14, 0x1A2138,
        0xF0F4FF, 0xB6BFE0, 0x808CB8,
        0x00E5FF, 0xB04DFF, 0xFF007F,
        0xFF3B6B, 0x3BE0A0,
        0x4E1826, 0x2B0C14, 0xC23A5E, 0xFF8AA6,
        true, 0x00E5FF, 0xB04DFF, 0xFF007F, 0x061020, 0x061020,
        L"JINX", L""
    },
    {   // AKALI - neon emerald #00FF88 - electric teal #00E5FF - deep crimson #B8141F
        0x030908, 0x061411,
        0x1F463B, 0x7AD8BC, 0x040A08,
        0x0F231D, 0x091512,
        0x143029, 0x0B1B17,
        0x040A09, 0x122720,
        0xEEFBF5, 0xB2D4C7, 0x7FA595,
        0x00FF88, 0x00E5FF, 0xB8141F,
        0xFF4D4D, 0x00FF88,
        0x4A0D12, 0x22070A, 0xB0141F, 0xFF6B6B,
        false, 0x4DFFB0, 0x00CC66, 0x00CC66, 0x02150C, 0x02150C,
        L"AKALI", L"\u5FCD\u5F71"
    },
};

// ============================================================ Sliders
//  Same slider ranges as the previous version (integer positions; converted in applySlider).
struct SliderDef {
    int minPos, maxPos;
    const wchar_t* name;
    const wchar_t* hint;
};

const SliderDef kSliders[6] = {
    { 10, 600, L"FOV",         L"half-angle around crosshair" },
    { 1,  50,  L"Smoothing",   L"fraction corrected per frame" },
    { 5,  100, L"Max step",    L"px per frame" },
    { 0,  30,  L"Jitter",      L"gaussian sigma (px)" },
    { 5,  300, L"Mouse scale", L"screen px \u2192 mouse counts" },
    { 50, 500, L"Poll rate",   L"loop frequency (Hz)" },
};

const wchar_t* const kTargetNames[3] = {
    L"Closest to crosshair", L"Closest distance", L"Lowest health"
};

std::wstring toWide(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    if (n <= 0) return {};
    std::wstring w(static_cast<size_t>(n - 1), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, w.data(), n);
    return w;
}

inline int posOf(float v, float mul) {
    return static_cast<int>(v * mul + (v >= 0.f ? 0.5f : -0.5f));
}

inline int sliderPosFromCfg(int i, const Config& c) {
    switch (i) {
    case 0:  return posOf(c.fovDegrees, 100.f);
    case 1:  return posOf(c.smoothFactor, 100.f);
    case 2:  return posOf(c.maxStepPixels, 10.f);
    case 3:  return posOf(c.jitterSigma, 10.f);
    case 4:  return c.angleMode ? posOf(c.angleScale, 10.f) : posOf(c.pixelToMouseScale, 100.f);
    default: return c.pollHz;
    }
}

std::wstring sliderValueText(int i, const Config& c) {
    wchar_t b[48];
    switch (i) {
    case 0:  swprintf_s(b, L"%.2f\u00B0", c.fovDegrees); break;
    case 1:  swprintf_s(b, L"%.2f", c.smoothFactor); break;
    case 2:  swprintf_s(b, L"%.1f px", c.maxStepPixels); break;
    case 3:  swprintf_s(b, L"%.1f px", c.jitterSigma); break;
    case 4:  if (c.angleMode) swprintf_s(b, L"%.1f /deg", c.angleScale); else swprintf_s(b, L"%.2f", c.pixelToMouseScale); break;
    default: swprintf_s(b, L"%d Hz", c.pollHz); break;
    }
    return b;
}

// ============================================================ GDI+ helpers
inline Color C(UINT rgb, BYTE a = 255) {
    return Color(a, static_cast<BYTE>((rgb >> 16) & 0xFF), static_cast<BYTE>((rgb >> 8) & 0xFF),
                 static_cast<BYTE>(rgb & 0xFF));
}

inline REAL midX(const RECT& r) { return (static_cast<REAL>(r.left) + static_cast<REAL>(r.right)) * 0.5f; }
inline REAL midY(const RECT& r) { return (static_cast<REAL>(r.top) + static_cast<REAL>(r.bottom)) * 0.5f; }
inline RectF toRectF(const RECT& r) {
    return RectF(static_cast<REAL>(r.left), static_cast<REAL>(r.top),
                 static_cast<REAL>(r.right - r.left), static_cast<REAL>(r.bottom - r.top));
}

void addRound(GraphicsPath& p, REAL x, REAL y, REAL w, REAL h, REAL rad) {
    REAL d = rad * 2.f;
    if (d > w) d = w;
    if (d > h) d = h;
    if (d <= 0.f) { p.AddRectangle(RectF(x, y, w, h)); return; }
    p.AddArc(x, y, d, d, 180.f, 90.f);
    p.AddArc(x + w - d, y, d, d, 270.f, 90.f);
    p.AddArc(x + w - d, y + h - d, d, d, 0.f, 90.f);
    p.AddArc(x, y + h - d, d, d, 90.f, 90.f);
    p.CloseFigure();
}

bool familyExists(const wchar_t* name) {
    InstalledFontCollection col;
    const INT n = col.GetFamilyCount();
    if (n <= 0) return false;
    std::vector<FontFamily> fams(static_cast<size_t>(n));
    INT found = 0;
    if (col.GetFamilies(n, fams.data(), &found) != Ok) return false;
    for (INT i = 0; i < found; ++i) {
        WCHAR buf[LF_FACESIZE] = {};
        fams[static_cast<size_t>(i)].GetFamilyName(buf);
        if (wcscmp(buf, name) == 0) return true;
    }
    return false;
}

// ============================================================ v4 notices
void pushToast(std::wstring& text, unsigned long long& until, bool& ok, const wchar_t* msg, bool good)
{
    text = msg;
    until = GetTickCount64() + 2600;
    ok = good;
}

} // namespace

// =============================================================================
//  Gui::Impl - all state, drawing and event handling
// =============================================================================
struct Gui::Impl {
    Runtime*  rt_   = nullptr;
    HINSTANCE inst_ = nullptr;
    HWND      hwnd_ = nullptr;
    ULONG_PTR gdiToken_ = 0;

    // ---- DPI scale (GUI thread only is DPI-aware; the aim loop / overlay are untouched)
    float    scale_ = 1.f;               // dpi / 96  (example: 125% -> 1.25)
    int      winW_  = kW;                // actual window size in physical pixels
    int      winH_  = kH;

    // ---- UI state ----
    int      style_           = 0;       // 0 = JINX · 1 = AKALI
    uint32_t selProfile_      = 0;       // profile currently shown (0 = Default)
    uint32_t lastHero_        = 0;       // last hero_id seen from the game
    uint32_t lastCfgVersion_  = 0xFFFFFFFFu;
    bool     savePending_     = false;
    unsigned long long saveAt_ = 0;
    std::wstring lastSig_;               // live status signature (redraw only on change)

    // ---- v4 UI state ----
    int          page_          = PG_AIM;   // active page (sidebar)
    int          accentIdx_     = -1;      // -1 = theme default accent
    std::wstring toastText_;
    unsigned long long toastUntil_ = 0;
    bool         toastOk_       = true;

    void showToast(const wchar_t* msg, bool ok = true) {
        pushToast(toastText_, toastUntil_, toastOk_, msg, ok);
        InvalidateRect(hwnd_, nullptr, FALSE);
    }

    // ---- profile list ----
    std::vector<uint32_t> profileIds_;   // Default + all heroes (same order as heroes::all)
    std::vector<uint32_t> filtered_;     // current search results
    bool         popupOpen_   = false;
    int          popupScroll_ = 0;
    int          popupSel_    = -1;
    std::wstring search_;
    bool         caretOn_     = true;

    // ---- interaction ----
    int  hover_         = H_NONE;
    int  hoverRow_      = -1;
    int  pressed_       = H_NONE;
    int  dragSlider_    = -1;
    bool trackingLeave_ = false;

    // ---- element rects (computed once in layout) ----
    RECT rcClose_{}, rcMin_{}, rcStyleBox_{}, rcStyle_[2]{};
    RECT rcStatus_{}, rcProfile_{}, rcAim_{}, rcExit_{}, rcTg_[3]{};
    RECT rcTune_{}, rcSliderRow_[6]{}, rcSliderHit_[6]{};
    RECT rcSegCard_{}, rcSeg_[3]{};
    RECT rcSave_{}, rcReload_{}, rcDefault_{};
    RECT rcPopup_{}, rcSearch_{}, rcList_{};

    // ---- v4 rects ----
    RECT rcSide_[PG_COUNT]{};          // sidebar page buttons
    RECT rcRadar_{};                   // live target radar panel (AIM page)
    RECT rcPreset_[4]{};               // preset buttons (TUNING page)
    RECT rcExport_{}, rcImport_{};     // profiles page tools
    RECT rcQuick_{};                   // quick profile search box (Ctrl+K)
    RECT rcVerify_{};                  // RUN VERIFY button (HEALTH page)
    RECT rcAccent_[6]{};               // accent swatches (ABOUT page)
    static constexpr int kSideW = 64;  // sidebar width
    static constexpr int kPanelL = 16 + kSideW + 6; // content left edge when sidebar is shown

    // ---- GDI+ resources ----
    HDC      memDc_  = nullptr;
    HBITMAP  bmp_    = nullptr;
    HBITMAP  oldBmp_ = nullptr;
    int      bw_ = 0, bh_ = 0;
    std::map<int, std::unique_ptr<Font>> fonts_;
    //  Must be created after GdiplusStartup (StringFormat before init stays unaligned!)
    std::unique_ptr<StringFormat> sfL_, sfC_, sfR_, sfLE_, sfCE_, sfRE_;
    std::unique_ptr<Font> markFont_;     // kanji font (AKALI) - may be nullptr
    std::unique_ptr<Font> markFontBig_;  // larger copy for the title glyph

    // ------------------------------------------------------------------ lifecycle
    ~Impl() { releaseResources(); if (gdiToken_) { GdiplusShutdown(gdiToken_); gdiToken_ = 0; } }

    int run(Runtime* rt, HINSTANCE inst);
    static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    LRESULT handle(UINT msg, WPARAM wp, LPARAM lp);

    // ------------------------------------------------------------------ setup
    void initFormats() {
        sfL_  = std::make_unique<StringFormat>();
        sfC_  = std::make_unique<StringFormat>();
        sfR_  = std::make_unique<StringFormat>();
        sfLE_ = std::make_unique<StringFormat>();
        sfCE_ = std::make_unique<StringFormat>();
        sfRE_ = std::make_unique<StringFormat>();
        StringFormat* fmts[6] = { sfL_.get(), sfC_.get(), sfR_.get(), sfLE_.get(), sfCE_.get(), sfRE_.get() };
        for (int i = 0; i < 6; ++i) {
            fmts[i]->SetAlignment(i % 3 == 0 ? StringAlignmentNear
                                   : (i % 3 == 1 ? StringAlignmentCenter : StringAlignmentFar));
            fmts[i]->SetLineAlignment(StringAlignmentCenter);
            fmts[i]->SetFormatFlags(StringFormatFlagsNoWrap);
            fmts[i]->SetTrimming(i >= 3 ? StringTrimmingEllipsisCharacter : StringTrimmingNone);
            fmts[i]->SetHotkeyPrefix(HotkeyPrefixNone);
        }
    }

    void initMarkFont() {
        static const wchar_t* const kCjkCandidates[] = {
            L"MS Gothic", L"Yu Gothic UI", L"Meiryo", L"Microsoft YaHei UI", L"SimSun"
        };
        for (const wchar_t* fam : kCjkCandidates) {
            if (familyExists(fam)) {
                markFont_ = std::make_unique<Font>(fam, 22.f, FontStyleBold, UnitPixel);
                markFontBig_ = std::make_unique<Font>(fam, 27.f, FontStyleBold, UnitPixel);
                return;
            }
        }
    }

    void layout() {
        // v4: sidebar is the left rail; everything else lives in the content column right of it
        const int SL = kM, SR = kM + kSideW - 4;           // sidebar rail
        const int L = SR + 10, R = kW - kM;                // content column

        // ---- title bar (full width)
        rcClose_    = { kW - kM - 30, 11, kW - kM, 41 };
        rcMin_      = { kW - kM - 64, 11, kW - kM - 34, 41 };
        rcStyleBox_ = { kW - kM - 70 - 140, 11, kW - kM - 70, 41 };
        rcStyle_[0] = { rcStyleBox_.left + 3, 14, rcStyleBox_.left + 3 + 66, 38 };
        rcStyle_[1] = { rcStyle_[0].right + 2, 14, rcStyle_[0].right + 2 + 66, 38 };

        // ---- sidebar rail rects (left)
        for (int i = 0; i < PG_COUNT; ++i) {
            rcSide_[i] = { SL, 64 + i * 46, SR, 64 + i * 46 + 42 };
        }

        // ---- status card
        rcStatus_ = { L, 60, R, 126 };

        // ---- profile picker
        rcProfile_ = { L, 150, R, 188 };

        // ---- aim / exit
        rcAim_  = { L, 200, R - 108, 250 };
        rcExit_ = { R - 100, 200, R, 250 };

        // ---- toggle cards (FOV circle - Angle mode - Wall check)
        {
            const int w3 = (R - L - 8) / 3;
            rcTg_[0] = { L, 260, L + w3, 302 };
            rcTg_[1] = { L + w3 + 4, 260, L + 2 * w3 + 4, 302 };
            rcTg_[2] = { L + 2 * w3 + 8, 260, R, 302 };
        }

        // ---- tuning card + 6 slider rows
        rcTune_ = { L, 104, R, 620 };
        for (int i = 0; i < 6; ++i) {
            const int top = 134 + i * 78;
            rcSliderRow_[i] = { L + 16, top, R - 16, top + 64 };
            rcSliderHit_[i] = { L + 12, top + 30, R - 12, top + 64 };
        }

        // ---- target priority segmented control
        rcSegCard_ = { L, 680, R, 718 };
        {
            const int innerL = L + 3, innerR = R - 3, gap = 4;
            const int wSeg = (innerR - innerL - gap * 2) / 3;
            for (int i = 0; i < 3; ++i) {
                const int x0 = innerL + i * (wSeg + gap);
                rcSeg_[i] = { x0, 683, x0 + wSeg, 715 };
            }
        }

        // ---- bottom buttons
        // three equal buttons across the content column (no overlap)
        {
            const int gap = 8;
            const int bw = (R - L - 2 * gap) / 3;
            rcSave_    = { L,                730, L + bw,                 768 };
            rcReload_  = { L + bw + gap,     730, L + 2 * bw + gap,       768 };
            rcDefault_ = { L + 2 * bw + 2 * gap, 730, R,                 768 };
        }

        // ---- v4: AIM page radar panel (content column, below the toggles)
        rcRadar_ = { L, 312, R, 668 };

        // ---- v4: TUNING page presets row (top of the content column)
        {
            const int pw = (R - L - 12) / 4;
            for (int i = 0; i < 4; ++i) {
                const int x0 = L + i * (pw + 4);
                rcPreset_[i] = { x0, 60, x0 + pw, 96 };
            }
        }

        // ---- v4: PROFILES page tools
        rcExport_ = { L, 720, L + 180, 756 };
        rcImport_ = { L + 188, 720, L + 368, 756 };
        rcQuick_  = { L, 64, R, 100 };

        // ---- v4: HEALTH page verify button
        rcVerify_ = { L, 500, R, 548 };

        // ---- v4: ABOUT page accent swatches (row of 6, centered in the content column)
        {
            const int sw = 52, gap = 8;
            const int total = 6 * sw + 5 * gap;
            int x0 = L + (R - L - total) / 2;
            for (int i = 0; i < 6; ++i) {
                rcAccent_[i] = { x0, 520, x0 + sw, 560 };
                x0 += sw + gap;
            }
        }
    }

    void popupLayout() {
        int rows = static_cast<int>(filtered_.size());
        if (rows > kPopRows) rows = kPopRows;
        if (rows < 1) rows = 1;
        rcPopup_.left   = kM;
        rcPopup_.right  = kW - kM;
        rcPopup_.top    = rcProfile_.bottom + 4;
        rcSearch_ = { rcPopup_.left + 8, rcPopup_.top + 8, rcPopup_.right - 8, rcPopup_.top + 40 };
        rcList_   = { rcPopup_.left + 8, rcPopup_.top + 46, rcPopup_.right - 8,
                      rcPopup_.top + 46 + rows * kRowH };
        rcPopup_.bottom = rcList_.bottom + 8;
    }

    void releaseResources() {
        if (memDc_) {
            if (oldBmp_) { SelectObject(memDc_, oldBmp_); oldBmp_ = nullptr; }
            if (bmp_) { DeleteObject(bmp_); bmp_ = nullptr; }
            DeleteDC(memDc_);
            memDc_ = nullptr;
        }
        bw_ = bh_ = 0;
        fonts_.clear();
        markFont_.reset();
        markFontBig_.reset();
    }

    // Converts a physical pixel (message coordinates) -> logical layout unit (96 DPI)
    int toLogical(int v) const {
        return static_cast<int>(std::floor(static_cast<float>(v) / scale_));
    }

    // ------------------------------------------------------------------ runtime glue
    void scheduleSave() { savePending_ = true; saveAt_ = GetTickCount64() + 400; }

    void doSave() {
        if (!rt_) return;
        savePending_ = false;
        const bool a = rt_->saveBase();
        const bool b = rt_->saveProfiles();
        log_::info("auto-save: config=%s profiles=%s", a ? "ok" : "FAIL", b ? "ok" : "FAIL");
    }

    void applySlider(int i, int pos) {
        if (!rt_) return;
        pos = std::clamp(pos, kSliders[i].minPos, kSliders[i].maxPos);
        Config t = rt_->snapshotProfile(selProfile_);
        switch (i) {
        case 0: t.fovDegrees        = static_cast<float>(pos) / 100.f; break;
        case 1: t.smoothFactor      = static_cast<float>(pos) / 100.f; break;
        case 2: t.maxStepPixels     = static_cast<float>(pos) / 10.f;  break;
        case 3: t.jitterSigma       = static_cast<float>(pos) / 10.f;  break;
        case 4: if (t.angleMode) t.angleScale = static_cast<float>(pos) / 10.f; else t.pixelToMouseScale = static_cast<float>(pos) / 100.f; break;
        default: t.pollHz           = pos;                             break;
        }
        rt_->setProfile(selProfile_, t);
        scheduleSave();
    }

    void setStyle(int idx) {
        if (!rt_ || idx < 0 || idx > 1) return;
        if (style_ != idx) {
            style_ = idx;
            SetWindowTextW(hwnd_, idx == 1 ? L"Project OW AIM ASSIST \u2014 AKALI"
                                           : L"Project OW AIM ASSIST \u2014 JINX");
        }
        Config c = rt_->snapshotCfg();   c.guiStyle = idx; rt_->setCfg(c);
        Config b = rt_->snapshotBase();  b.guiStyle = idx; rt_->setBaseCfg(b);
        scheduleSave();
        log_::info("gui style -> %s", idx == 1 ? "AKALI" : "JINX");
        InvalidateRect(hwnd_, nullptr, FALSE);
    }

    void syncFromRuntime() {
        if (!rt_) return;
        const uint32_t v = rt_->cfgVersion.load();
        if (v == lastCfgVersion_) return;
        lastCfgVersion_ = v;
        // Theme may change from outside (Reload / editing config.ini)
        const int st = rt_->snapshotCfg().guiStyle == 1 ? 1 : 0;
        style_ = st;
        InvalidateRect(hwnd_, nullptr, FALSE);
    }

    void selectProfile(uint32_t id) {
        if (std::find(profileIds_.begin(), profileIds_.end(), id) == profileIds_.end()) return;
        if (selProfile_ == id) return;
        selProfile_ = id;
        InvalidateRect(hwnd_, nullptr, FALSE);
    }

    // ------------------------------------------------------------------ popup
    void refilter() {
        filtered_.clear();
        std::wstring q = search_;
        for (auto& ch : q) ch = static_cast<wchar_t>(towlower(ch));
        const auto match = [&q](const std::wstring& hay) {
            if (q.empty()) return true;
            std::wstring h = hay;
            for (auto& ch : h) ch = static_cast<wchar_t>(towlower(ch));
            return h.find(q) != std::wstring::npos;
        };
        if (match(L"Default \u2014 all heroes")) filtered_.push_back(0);
        for (uint32_t id : profileIds_) {
            if (id == 0) continue;
            wchar_t hx[96];
            swprintf_s(hx, L"0x%04X %ls", id, toWide(heroes::nameOf(id)).c_str());
            if (match(hx)) filtered_.push_back(id);
        }
        const int maxScroll = std::max(0, static_cast<int>(filtered_.size()) - kPopRows);
        popupScroll_ = std::clamp(popupScroll_, 0, maxScroll);
    }

    void openPopup() {
        popupOpen_ = true;
        search_.clear();
        caretOn_ = true;
        popupScroll_ = 0;
        refilter();
        popupSel_ = -1;
        for (int i = 0; i < static_cast<int>(filtered_.size()); ++i) {
            if (filtered_[static_cast<size_t>(i)] == selProfile_) { popupSel_ = i; break; }
        }
        if (popupSel_ >= kPopRows) popupScroll_ = popupSel_ - kPopRows + 1;
        popupLayout();
        InvalidateRect(hwnd_, nullptr, FALSE);
    }

    void closePopup() {
        if (!popupOpen_) return;
        popupOpen_ = false;
        search_.clear();
        hoverRow_ = -1;
        InvalidateRect(hwnd_, nullptr, FALSE);
    }

    void pickProfile(uint32_t id) {
        selectProfile(id);
        closePopup();
    }

    void moveSel(int d) {
        if (filtered_.empty()) return;
        int s = popupSel_ + d;
        if (s < 0) s = 0;
        if (s >= static_cast<int>(filtered_.size())) s = static_cast<int>(filtered_.size()) - 1;
        popupSel_ = s;
        if (popupSel_ < popupScroll_) popupScroll_ = popupSel_;
        if (popupSel_ >= popupScroll_ + kPopRows) popupScroll_ = popupSel_ - kPopRows + 1;
        popupScroll_ = std::clamp(popupScroll_, 0,
                                  std::max(0, static_cast<int>(filtered_.size()) - kPopRows));
        InvalidateRect(hwnd_, nullptr, FALSE);
    }

    // ------------------------------------------------------------------ hit testing
    int hitTest(int x, int y) const {
        const POINT pt{ x, y };
        if (popupOpen_) return PtInRect(&rcPopup_, pt) ? H_POPUP : H_NONE;

        // sidebar is always active
        for (int i = 0; i < PG_COUNT; ++i) {
            if (PtInRect(&rcSide_[i], pt)) return H_PAGE_BASE + i;
        }

        if (PtInRect(&rcClose_, pt)) return H_CLOSE;
        if (PtInRect(&rcMin_, pt))   return H_MIN;
        if (PtInRect(&rcStyle_[0], pt)) return H_STYLE_JINX;
        if (PtInRect(&rcStyle_[1], pt)) return H_STYLE_AKALI;

        switch (page_) {
        case PG_AIM:
            if (PtInRect(&rcAim_, pt))   return H_AIM;
            if (PtInRect(&rcExit_, pt))  return H_EXIT;
            if (PtInRect(&rcTg_[0], pt)) return H_TG_OVERLAY;
            if (PtInRect(&rcTg_[1], pt)) return H_TG_ANGLE;
            if (PtInRect(&rcTg_[2], pt)) return H_TG_VIS;
            break;
        case PG_TUNING:
            for (int i = 0; i < 6; ++i) {
                if (PtInRect(&rcSliderHit_[i], pt)) return H_SL_BASE + i;
            }
            for (int i = 0; i < 4; ++i) {
                if (PtInRect(&rcPreset_[i], pt)) return H_PRESET_BASE + i;
            }
            for (int i = 0; i < 3; ++i) {
                if (PtInRect(&rcSeg_[i], pt)) return H_SEG_0 + i;
            }
            if (PtInRect(&rcSave_, pt))    return H_SAVE;
            if (PtInRect(&rcReload_, pt))  return H_RELOAD;
            if (PtInRect(&rcDefault_, pt)) return H_DEFAULTS;
            break;
        case PG_PROFILES:
            if (PtInRect(&rcProfile_, pt)) return H_PROFILE;
            if (PtInRect(&rcExport_, pt))  return H_EXPORT;
            if (PtInRect(&rcImport_, pt))  return H_IMPORT;
            break;
        case PG_HEALTH:
            if (PtInRect(&rcVerify_, pt))  return H_VERIFY;
            break;
        case PG_ABOUT:
            for (int i = 0; i < 6; ++i) {
                if (PtInRect(&rcAccent_[i], pt)) return H_ACCENT_BASE + i;
            }
            break;
        default: break;
        }
        return H_NONE;
    }

    void trackLeave() {
        if (trackingLeave_) return;
        TRACKMOUSEEVENT tme{};
        tme.cbSize = sizeof(tme);
        tme.dwFlags = TME_LEAVE;
        tme.hwndTrack = hwnd_;
        if (TrackMouseEvent(&tme)) trackingLeave_ = true;
    }

    // ------------------------------------------------------------------ mouse / keys
    void setSliderFromX(int i, int x) {
        const RECT& row = rcSliderRow_[i];
        const float x0 = static_cast<float>(row.left + kThumbPadL);
        const float x1 = static_cast<float>(row.right - kThumbPadR);
        float t = (x1 > x0) ? (static_cast<float>(x) - x0) / (x1 - x0) : 0.f;
        t = std::clamp(t, 0.f, 1.f);
        const SliderDef& d = kSliders[i];
        const int pos = d.minPos + static_cast<int>(std::lroundf(t * static_cast<float>(d.maxPos - d.minPos)));
        applySlider(i, pos);
    }

    // ---- v4: page switching
    void setPage(int p) {
        if (p < 0 || p >= PG_COUNT) return;
        if (page_ == p) return;
        page_ = p;
        if (popupOpen_) closePopup();
        InvalidateRect(hwnd_, nullptr, FALSE);
    }

    // ---- v4: apply a tuning preset to the currently edited profile
    void applyPreset(int idx) {
        if (!rt_) return;
        if (idx < 0 || idx >= 4) return;
        const PresetDef& p = kPresets[idx];
        Config t = rt_->snapshotProfile(selProfile_);
        t.fovDegrees        = p.fov;
        t.smoothFactor      = p.smooth;
        t.maxStepPixels     = p.step;
        t.jitterSigma       = p.jitter;
        t.pixelToMouseScale = p.px;
        t.angleScale        = p.angle;
        t.targetMode        = p.target;
        rt_->setProfile(selProfile_, t);
        scheduleSave();
        log_::info("preset %d applied (gui)", idx);
        showToast(L"Preset applied", true);
    }

    // ---- v4: export / import profiles
    void exportProfiles() {
        if (!rt_) return;
        const bool ok = rt_->saveProfiles();
        showToast(ok ? L"Export: profiles.ini written" : L"Export failed", ok);
        log_::info("export profiles: %s", ok ? "ok" : "FAIL");
    }

    void importProfiles() {
        if (!rt_) return;
        const bool ok = rt_->reloadFromDisk();
        if (ok) refreshFromView();
        showToast(ok ? L"Import: profiles.ini reloaded" : L"Import failed", ok);
        log_::info("import profiles: %s", ok ? "ok" : "FAIL");
    }

    void refreshFromView() {
        lastCfgVersion_ = 0xFFFFFFFFu;
        InvalidateRect(hwnd_, nullptr, FALSE);
    }

    // ---- v4: effective theme (accent override applied on a copy)
    Theme activeTheme() const {
        Theme T = kThemes[style_];
        if (accentIdx_ >= 0 && accentIdx_ < 6) {
            const UINT a = kAccents[accentIdx_].col;
            T.accent = a;
            T.accent2 = a;
        }
        return T;
    }

    void setAccent(int idx) {
        if (!rt_ || idx < 0 || idx >= 6) return;
        accentIdx_ = idx;
        showToast(L"Accent changed", true);
        InvalidateRect(hwnd_, nullptr, FALSE);
    }

    void onVerify() {
        if (!rt_) return;
        log_::info("onVerify: start");
        // Run the standalone tool in a separate process; stdout is redirected to offsets_report.txt
        char exeDir[MAX_PATH] = {};
        GetModuleFileNameA(nullptr, exeDir, MAX_PATH);
        std::string dir(exeDir);
        const size_t sl = dir.find_last_of("\\/");
        dir = (sl == std::string::npos) ? "." : dir.substr(0, sl);
        const std::string tool = dir + "\\ow2_offsets.exe";
        const std::string rep = dir + "\\offsets_report.txt";
        DeleteFileA(rep.c_str());
        log_::info("onVerify: tool=%s dir=%s", tool.c_str(), dir.c_str());

        STARTUPINFOA si{}; si.cb = sizeof(si);
        PROCESS_INFORMATION pi{};
        std::string cmd = "\"" + tool + "\" --verify";
        std::vector<char> cmdBuf(cmd.begin(), cmd.end()); cmdBuf.push_back(0);
        log_::info("onVerify: spawning");
        const BOOL ok = CreateProcessA(nullptr, cmdBuf.data(), nullptr, nullptr, FALSE, 0, nullptr, dir.c_str(), &si, &pi);
        log_::info("onVerify: spawned ok=%d", (int)ok);
        VerifyInfo vi;
        vi.ran = true;
        if (ok) {
            WaitForSingleObject(pi.hProcess, 8000);
            DWORD code = 1;
            GetExitCodeProcess(pi.hProcess, &code);
            CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
            vi.ok = (code == 0);
        }
        log_::info("onVerify: parse report");
        std::ifstream f(rep);
        std::string line;
        while (std::getline(f, line)) {
            if (line.rfind("[FAIL]", 0) == 0 && vi.firstFail.empty()) {
                size_t a = line.find(']');
                if (a != std::string::npos) {
                    a++;
                    while (a < line.size() && line[a] == ' ') ++a;
                    size_t b = line.find(' ', a);
                    vi.firstFail = line.substr(a, b == std::string::npos ? std::string::npos : b - a);
                }
            }
            if (line.rfind("RESULT:", 0) == 0) {
                int okc = 0, sus = 0, fl = 0;
                if (sscanf_s(line.c_str(), "RESULT: %d OK, %d SUSPECT, %d FAIL", &okc, &sus, &fl) == 3) {
                    vi.okCount = okc; vi.suspect = sus; vi.fail = fl;
                    vi.ok = (fl == 0);
                }
            }
        }
        vi.when = GetTickCount64();
        if (!ok) { vi.ok = false; vi.fail = 1; if (vi.firstFail.empty()) vi.firstFail = "spawn"; }
        log_::info("onVerify: parsed okc=%d sus=%d fl=%d first=%s", vi.okCount, vi.suspect, vi.fail, vi.firstFail.c_str());
        log_::info("onVerify: before setVerifyInfo rt=%p", (void*)rt_);
        log_::info("onVerify: about to touch verifyMtx %p verifyInfo ok=%d", (void*)&rt_->verifyMtx, (int)rt_->verifyInfo.ok);
        {
            std::lock_guard<std::mutex> lk(rt_->verifyMtx);
            log_::info("onVerify: locked; dest ss=%zu cap=%zu", rt_->verifyInfo.firstFail.size(), rt_->verifyInfo.firstFail.capacity());
            rt_->verifyInfo.ran = vi.ran;
            rt_->verifyInfo.ok = vi.ok;
            rt_->verifyInfo.okCount = vi.okCount;
            rt_->verifyInfo.suspect = vi.suspect;
            rt_->verifyInfo.fail = vi.fail;
            rt_->verifyInfo.when = vi.when;
            rt_->verifyInfo.firstFail = vi.firstFail;
        }
        log_::info("onVerify: setVerifyInfo done");
        wchar_t msg[128];
        if (vi.ok) swprintf_s(msg, 128, L"VERIFY: %d OK - all good", vi.okCount);
        else       swprintf_s(msg, 128, L"VERIFY FAILED: %d FAIL - %hs", vi.fail, vi.firstFail.empty() ? "see report" : vi.firstFail.c_str());
        log_::info("onVerify: msg built");
        showToast(msg, vi.ok);
        log_::info("onVerify: toast done");
        log_::info("gui verify: ok=%d fail=%d first=%s", vi.okCount, vi.fail, vi.firstFail.c_str());
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
    void activate(int h) {
        if (!rt_) return;
        switch (h) {
        case H_AIM: {
            const bool now = !rt_->aimEnabled.load();
            rt_->aimEnabled.store(now);
            log_::info("aim %s (gui)", now ? "ON" : "OFF");
            break;
        }
        case H_EXIT:
            rt_->stop.store(true);
            break;
        case H_SAVE:
            doSave();
            break;
        case H_RELOAD:
            if (rt_->reloadFromDisk()) {
                log_::info("config + profiles reloaded (gui)");
                syncFromRuntime();
            } else {
                log_::error("reload failed: %s", rt_->configPath.c_str());
            }
            break;
        case H_DEFAULTS: {
            Config def;
            rt_->setProfile(selProfile_, def);
            scheduleSave();
            log_::info("profile reset to defaults (gui)");
            break;
        }
        case H_EXPORT: exportProfiles(); break;
        case H_IMPORT: importProfiles(); break;
        case H_VERIFY: onVerify(); break;
        default:
            if (h >= H_PAGE_BASE && h < H_PAGE_BASE + PG_COUNT) { setPage(h - H_PAGE_BASE); return; }
            if (h >= H_PRESET_BASE && h < H_PRESET_BASE + 4) { applyPreset(h - H_PRESET_BASE); break; }
            if (h >= H_ACCENT_BASE && h < H_ACCENT_BASE + 6) { setAccent(h - H_ACCENT_BASE); return; }
            break;
        }
        InvalidateRect(hwnd_, nullptr, FALSE);
    }

    void onMouseMove(int x, int y) {
        trackLeave();
        if (dragSlider_ >= 0) setSliderFromX(dragSlider_, x);

        int h = hitTest(x, y);
        int row = -1;
        if (popupOpen_ && h == H_POPUP) {
            const POINT pt{ x, y };
            if (PtInRect(&rcList_, pt)) {
                const int r = (y - rcList_.top) / kRowH;
                const int idx = popupScroll_ + r;
                if (r >= 0 && r < kPopRows && idx >= 0 && idx < static_cast<int>(filtered_.size()))
                    row = idx;
            }
        }
        if (h != hover_ || row != hoverRow_) {
            hover_ = h;
            hoverRow_ = row;
            InvalidateRect(hwnd_, nullptr, FALSE);
        }
    }

    void onLButtonDown(int x, int y) {
        if (!rt_) return;
        SetFocus(hwnd_);
        const POINT pt{ x, y };

        if (popupOpen_) {
            if (PtInRect(&rcPopup_, pt)) {
                if (PtInRect(&rcList_, pt)) {
                    const int r = (y - rcList_.top) / kRowH;
                    const int idx = popupScroll_ + r;
                    if (r >= 0 && r < kPopRows && idx >= 0 && idx < static_cast<int>(filtered_.size()))
                        pickProfile(filtered_[static_cast<size_t>(idx)]);
                }
                return;
            }
            closePopup();
            return;
        }

        const int h = hitTest(x, y);
        switch (h) {
        case H_CLOSE:
            PostMessageW(hwnd_, WM_CLOSE, 0, 0);
            break;
        case H_MIN:
            ShowWindow(hwnd_, SW_MINIMIZE);
            break;
        case H_STYLE_JINX:
            setStyle(0);
            break;
        case H_STYLE_AKALI:
            setStyle(1);
            break;
        case H_AIM:
        case H_EXIT:
        case H_SAVE:
        case H_RELOAD:
        case H_DEFAULTS:
            pressed_ = h;
            InvalidateRect(hwnd_, nullptr, FALSE);
            break;
        case H_TG_OVERLAY: {
            const bool now = !rt_->overlayVisible.load();
            rt_->overlayVisible.store(now);
            log_::info("overlay circle %s (gui)", now ? "ON" : "OFF");
            InvalidateRect(hwnd_, nullptr, FALSE);
            break;
        }
        case H_TG_ANGLE: {
            Config t = rt_->snapshotProfile(selProfile_);
            t.angleMode = !t.angleMode;
            rt_->setProfile(selProfile_, t);
            scheduleSave();
            InvalidateRect(hwnd_, nullptr, FALSE);
            break;
        }
        case H_TG_VIS: {
            Config t = rt_->snapshotProfile(selProfile_);
            t.visibility = !t.visibility;
            rt_->setProfile(selProfile_, t);
            scheduleSave();
            log_::info("wall check %s (gui)", t.visibility ? "ON" : "OFF");
            InvalidateRect(hwnd_, nullptr, FALSE);
            break;
        }
        case H_SEG_0:
        case H_SEG_1:
        case H_SEG_2: {
            Config t = rt_->snapshotProfile(selProfile_);
            t.targetMode = h - H_SEG_0;
            rt_->setProfile(selProfile_, t);
            scheduleSave();
            InvalidateRect(hwnd_, nullptr, FALSE);
            break;
        }
        case H_PROFILE:
            openPopup();
            break;
        default:
            if (h >= H_PAGE_BASE && h < H_PAGE_BASE + PG_COUNT) { setPage(h - H_PAGE_BASE); break; }
            if (h >= H_PRESET_BASE && h < H_PRESET_BASE + 4) { applyPreset(h - H_PRESET_BASE); break; }
            if (h >= H_ACCENT_BASE && h < H_ACCENT_BASE + 6) { setAccent(h - H_ACCENT_BASE); break; }
            if (h == H_EXPORT) { exportProfiles(); break; }
            if (h == H_IMPORT) { importProfiles(); break; }
            if (h == H_VERIFY) { onVerify(); break; }
            if (h >= H_SL_BASE && h < H_SL_BASE + 6) {
                const int i = h - H_SL_BASE;
                dragSlider_ = i;
                setSliderFromX(i, x);
                SetCapture(hwnd_);
                InvalidateRect(hwnd_, nullptr, FALSE);
            }
            break;
        }
    }

    void onLButtonUp(int x, int y) {
        if (dragSlider_ >= 0) {
            dragSlider_ = -1;
            if (GetCapture() == hwnd_) ReleaseCapture();
            InvalidateRect(hwnd_, nullptr, FALSE);
            return;
        }
        if (pressed_ != H_NONE) {
            const int was = pressed_;
            pressed_ = H_NONE;
            if (hitTest(x, y) == was) activate(was);
            InvalidateRect(hwnd_, nullptr, FALSE);
        }
    }

    void onWheel(int delta, int x, int y) {
        if (!rt_) return;
        if (popupOpen_) {
            const POINT pt{ x, y };
            if (!PtInRect(&rcPopup_, pt)) return;
            const int steps = delta / WHEEL_DELTA;
            popupScroll_ -= (steps == 0 ? (delta > 0 ? 1 : -1) : steps);
            popupScroll_ = std::clamp(popupScroll_, 0,
                                      std::max(0, static_cast<int>(filtered_.size()) - kPopRows));
            InvalidateRect(hwnd_, nullptr, FALSE);
            return;
        }
        const int h = hitTest(x, y);
        if (h >= H_SL_BASE) {
            const int i = h - H_SL_BASE;
            if (i < 0 || i >= 6) return;
            const int cur = sliderPosFromCfg(i, rt_->snapshotProfile(selProfile_));
            const int step = (delta > 0) ? 1 : -1;
            applySlider(i, cur + step);
            InvalidateRect(hwnd_, nullptr, FALSE);
        }
    }

    void onChar(wchar_t ch) {
        if (!popupOpen_) return;
        if (ch == L'\b') {
            if (!search_.empty()) {
                search_.pop_back();
                refilter();
                popupSel_ = filtered_.empty() ? -1 : 0;
                popupScroll_ = 0;
                caretOn_ = true;
                InvalidateRect(hwnd_, nullptr, FALSE);
            }
            return;
        }
        if (ch >= 32 && ch != 127 && search_.size() < 28) {
            search_.push_back(ch);
            refilter();
            popupSel_ = filtered_.empty() ? -1 : 0;
            popupScroll_ = 0;
            caretOn_ = true;
            InvalidateRect(hwnd_, nullptr, FALSE);
        }
    }

    std::wstring statusSignature() const {
        if (!rt_) return {};
        const ::Status s = rt_->snapshotStatus();
        wchar_t b[224];
        swprintf_s(b, L"%d|%d|%d|%d|%.1f|%d|%.0f|%d|%d|%u|%u|%d|",
                   s.attached ? 1 : 0, s.offsetsOk ? 1 : 0, s.entities, s.hasTarget ? 1 : 0,
                   s.targetDist, s.targetHealth, s.fps,
                   rt_->aimEnabled.load() ? 1 : 0, rt_->overlayVisible.load() ? 1 : 0,
                   rt_->heroId.load(), selProfile_, style_);
        return std::wstring(b) + toWide(s.message);
    }

    void onTimer() {
        if (!rt_) return;
        rt_->guiTick.fetch_add(1);
        if (rt_->stop.load()) {
            DestroyWindow(hwnd_);
            return;
        }

        // Follow the current hero automatically + select its profile (same behaviour as before)
        const uint32_t h = rt_->heroId.load();
        if (h != lastHero_) {
            lastHero_ = h;
            if (h != 0) {
                if (popupOpen_) closePopup();
                selectProfile(h);
            }
            InvalidateRect(hwnd_, nullptr, FALSE);
        }

        if (savePending_ && GetTickCount64() >= saveAt_) doSave();
        syncFromRuntime();

        if (popupOpen_) {
            caretOn_ = !caretOn_;
            InvalidateRect(hwnd_, &rcSearch_, FALSE);
        }

        const std::wstring sig = statusSignature();
        if (sig != lastSig_) {
            lastSig_ = sig;
            InvalidateRect(hwnd_, nullptr, FALSE);
        }

        { static int hb = 0; if (++hb >= 5) { hb = 0; log_::info("gui heartbeat"); } }
    }

    // ------------------------------------------------------------------ text
    Font* getFont(float px, bool bold) {
        const int key = static_cast<int>(px * 10.f + 0.5f) * 2 + (bold ? 1 : 0);
        auto it = fonts_.find(key);
        if (it != fonts_.end()) return it->second.get();
        auto f = std::make_unique<Font>(L"Segoe UI", px, bold ? FontStyleBold : FontStyleRegular, UnitPixel);
        Font* raw = f.get();
        fonts_[key] = std::move(f);
        return raw;
    }

    // align: 0 = left - 1 = center - 2 = right   |   ell = ellipsis trimming
    void txt(Graphics& g, const std::wstring& s, const RECT& r, float px, bool bold,
             const Color& col, int align = 0, bool ell = false) {
        if (s.empty()) return;
        Font* f = getFont(px, bold);
        if (!f) return;
        const StringFormat* sf = (align == 1) ? (ell ? sfCE_.get() : sfC_.get())
                                              : (align == 2 ? (ell ? sfRE_.get() : sfR_.get())
                                                            : (ell ? sfLE_.get() : sfL_.get()));
        SolidBrush br(col);
        const RectF rf = toRectF(r);
        g.DrawString(s.c_str(), static_cast<INT>(s.size()), f, rf, sf, &br);
    }

    float textW(Graphics& g, const std::wstring& s, float px, bool bold) {
        if (s.empty()) return 0.f;
        Font* f = getFont(px, bold);
        if (!f) return 0.f;
        RectF out;
        g.MeasureString(s.c_str(), static_cast<INT>(s.size()), f, RectF(0.f, 0.f, 1200.f, 100.f), sfL_.get(), &out);
        const float w = out.Width - px * 0.30f;   // GDI+ adds ~1/6 em padding per side
        return w > 0.f ? w : 0.f;
    }

    // ------------------------------------------------------------------ shapes
    void fillRR(Graphics& g, const RECT& r, float rad, const Color& col) {
        if (r.right <= r.left || r.bottom <= r.top) return;
        GraphicsPath p;
        addRound(p, static_cast<REAL>(r.left), static_cast<REAL>(r.top),
                 static_cast<REAL>(r.right - r.left), static_cast<REAL>(r.bottom - r.top), rad);
        SolidBrush b(col);
        g.FillPath(&b, &p);
    }

    void strokeRR(Graphics& g, const RECT& r, float rad, const Color& col, float width = 1.f) {
        if (r.right <= r.left || r.bottom <= r.top) return;
        GraphicsPath p;
        addRound(p, static_cast<REAL>(r.left) + 0.5f, static_cast<REAL>(r.top) + 0.5f,
                 static_cast<REAL>(r.right - r.left) - 1.f, static_cast<REAL>(r.bottom - r.top) - 1.f, rad);
        Pen pen(col, width);
        g.DrawPath(&pen, &p);
    }

    void fillRRGrad(Graphics& g, const RECT& r, float rad, const Color& c1, const Color& c2,
                    bool vertical = false) {
        if (r.right - r.left < 2 || r.bottom - r.top < 2) return;
        GraphicsPath p;
        addRound(p, static_cast<REAL>(r.left), static_cast<REAL>(r.top),
                 static_cast<REAL>(r.right - r.left), static_cast<REAL>(r.bottom - r.top), rad);
        const PointF a(static_cast<REAL>(r.left), static_cast<REAL>(r.top));
        const PointF b = vertical ? PointF(static_cast<REAL>(r.left), static_cast<REAL>(r.bottom))
                                  : PointF(static_cast<REAL>(r.right), static_cast<REAL>(r.top));
        LinearGradientBrush br(a, b, c1, c2);
        g.FillPath(&br, &p);
    }

    // Soft radial glow for the background
    void blob(Graphics& g, float cx, float cy, float radius, const Color& col) {
        GraphicsPath p;
        p.AddEllipse(cx - radius, cy - radius, radius * 2.f, radius * 2.f);
        PathGradientBrush br(&p);
        br.SetCenterColor(col);
        Color surround[1] = { Color(0, col.GetR(), col.GetG(), col.GetB()) };
        INT cnt = 1;
        br.SetSurroundColors(surround, &cnt);
        br.SetCenterPoint(PointF(cx, cy));
        g.FillPath(&br, &p);
    }

    // ------------------------------------------------------------------ metal / chamfer helpers
    static RECT insetR(const RECT& r, int d) { return RECT{ r.left + d, r.top + d, r.right - d, r.bottom - d }; }

    // Chamfer cut corners (octagon shape) - the metal plate look from the references
    void addChamfer(GraphicsPath& p, REAL x, REAL y, REAL w, REAL h, REAL cut) {
        if (w <= 0.f || h <= 0.f) return;
        if (cut <= 0.5f) { p.AddRectangle(RectF(x, y, w, h)); return; }
        if (cut * 2.f > w) cut = w * 0.5f;
        if (cut * 2.f > h) cut = h * 0.5f;
        PointF pts[8] = {
            PointF(x + cut, y), PointF(x + w - cut, y),
            PointF(x + w, y + cut), PointF(x + w, y + h - cut),
            PointF(x + w - cut, y + h), PointF(x + cut, y + h),
            PointF(x, y + h - cut), PointF(x, y + cut)
        };
        p.AddPolygon(pts, 8);
    }

    void fillCG(Graphics& g, const RECT& r, float cut, const Color& col) {
        if (r.right <= r.left || r.bottom <= r.top) return;
        GraphicsPath p;
        addChamfer(p, static_cast<REAL>(r.left), static_cast<REAL>(r.top),
                   static_cast<REAL>(r.right - r.left), static_cast<REAL>(r.bottom - r.top), cut);
        SolidBrush b(col);
        g.FillPath(&b, &p);
    }

    void fillCGV(Graphics& g, const RECT& r, float cut, const Color& top, const Color& bot) {
        if (r.right - r.left < 1 || r.bottom - r.top < 1) return;
        GraphicsPath p;
        addChamfer(p, static_cast<REAL>(r.left), static_cast<REAL>(r.top),
                   static_cast<REAL>(r.right - r.left), static_cast<REAL>(r.bottom - r.top), cut);
        LinearGradientBrush br(Point(r.left, r.top), Point(r.left, r.bottom), top, bot);
        g.FillPath(&br, &p);
    }

    void fillCGH(Graphics& g, const RECT& r, float cut, const Color& a, const Color& b) {
        if (r.right - r.left < 2 || r.bottom - r.top < 1) return;
        GraphicsPath p;
        addChamfer(p, static_cast<REAL>(r.left), static_cast<REAL>(r.top),
                   static_cast<REAL>(r.right - r.left), static_cast<REAL>(r.bottom - r.top), cut);
        LinearGradientBrush br(Point(r.left, r.top), Point(r.right, r.top), a, b);
        g.FillPath(&br, &p);
    }

    // Horizontal 3-stop gradient (0 / 0.5 / 1) - JINX
    void fillCGH3(Graphics& g, const RECT& r, float cut, const Color& a, const Color& b, const Color& c) {
        if (r.right - r.left < 2 || r.bottom - r.top < 1) return;
        GraphicsPath p;
        addChamfer(p, static_cast<REAL>(r.left), static_cast<REAL>(r.top),
                   static_cast<REAL>(r.right - r.left), static_cast<REAL>(r.bottom - r.top), cut);
        LinearGradientBrush br(Point(r.left, r.top), Point(r.right, r.top), a, c);
        Color blendC[3] = { a, b, c };
        REAL blendP[3] = { 0.f, 0.5f, 1.f };
        br.SetInterpolationColors(blendC, blendP, 3);
        g.FillPath(&br, &p);
    }

    void strokeCG(Graphics& g, const RECT& r, float cut, const Color& col, float width = 1.f) {
        if (r.right <= r.left || r.bottom <= r.top) return;
        GraphicsPath p;
        addChamfer(p, static_cast<REAL>(r.left) + 0.5f, static_cast<REAL>(r.top) + 0.5f,
                   static_cast<REAL>(r.right - r.left) - 1.f, static_cast<REAL>(r.bottom - r.top) - 1.f, cut);
        Pen pen(col, width);
        g.DrawPath(&pen, &p);
    }

    // Outer glow (3 nested transparent outlines)
    void glowCG(Graphics& g, const RECT& r, float cut, const Color& col, float width = 5.f) {
        for (int i = 3; i >= 1; --i) {
            const REAL w = width * static_cast<REAL>(i) / 3.f;
            GraphicsPath p;
            addChamfer(p, static_cast<REAL>(r.left) - w * 0.5f, static_cast<REAL>(r.top) - w * 0.5f,
                       static_cast<REAL>(r.right - r.left) + w, static_cast<REAL>(r.bottom - r.top) + w,
                       cut + w * 0.4f);
            Pen pen(Color(static_cast<BYTE>(20 + (3 - i) * 24), col.GetR(), col.GetG(), col.GetB()), 1.6f);
            g.DrawPath(&pen, &p);
        }
    }

    // Glowing corner brackets (neon accent on plate edges) + small corner handles
    //  c1: top-left corner - c2: bottom-right corner (second color = character accent)
    void trimCG(Graphics& g, const RECT& r, float cut, const Color& c1, const Color& c2, float w = 1.6f) {
        const REAL x = static_cast<REAL>(r.left) + 0.5f, y = static_cast<REAL>(r.top) + 0.5f;
        const REAL xr = static_cast<REAL>(r.right) - 0.5f, yb = static_cast<REAL>(r.bottom) - 0.5f;
        {
            Pen p(c1, w);
            g.DrawLine(&p, x, y + cut, x + cut, y);
            g.DrawLine(&p, x + cut, y, x + cut + 12.f, y);
            g.DrawLine(&p, x, y + cut, x, y + cut + 8.f);
        }
        {
            Pen p(c2, w);
            g.DrawLine(&p, xr, yb - cut, xr - cut, yb);
            g.DrawLine(&p, xr - cut, yb, xr - cut - 12.f, yb);
            g.DrawLine(&p, xr, yb - cut, xr, yb - cut - 8.f);
        }
        // Corner handles (3px squares) - from industrial HUD references
        {
            SolidBrush b1(c1);
            g.FillRectangle(&b1, x + cut * 0.5f - 1.6f, y + cut * 0.5f - 1.6f, 3.2f, 3.2f);
            SolidBrush b2(c2);
            g.FillRectangle(&b2, xr - cut * 0.5f - 1.6f, yb - cut * 0.5f - 1.6f, 3.2f, 3.2f);
        }
    }

    // Divider line with tick marks (like technical HUD headers)
    void ruleTicks(Graphics& g, REAL x0, REAL x1, REAL y, const Color& c) {
        if (x1 <= x0 + 12.f) return;
        Pen p(c, 1.f);
        g.DrawLine(&p, x0, y, x1, y);
        for (REAL x = x0 + 5.f; x < x1 - 3.f; x += 14.f) g.DrawLine(&p, x, y - 2.4f, x, y + 2.4f);
    }

    // Diagonal hazard stripes - industrial / metal accent
    void hazardStripes(Graphics& g, const RECT& r, const Color& c) {
        if (r.right <= r.left || r.bottom <= r.top) return;
        g.SetClip(RectF(static_cast<REAL>(r.left), static_cast<REAL>(r.top),
                        static_cast<REAL>(r.right - r.left), static_cast<REAL>(r.bottom - r.top)));
        Pen p(c, 3.f);
        const int h = r.bottom - r.top;
        for (int x = r.left - h; x < r.right + h; x += 9) {
            g.DrawLine(&p, static_cast<REAL>(x), static_cast<REAL>(r.bottom),
                       static_cast<REAL>(x + h), static_cast<REAL>(r.top));
        }
        g.ResetClip();
    }

    // Subtle noise/scratches inside an area (worn metal feel) - deterministic (same every paint)
    void grunge(Graphics& g, const RECT& r, float cut, const Color& col, int density = 700) {
        const int w = r.right - r.left, h = r.bottom - r.top;
        if (w < 10 || h < 8) return;
        GraphicsPath clipP;
        addChamfer(clipP, static_cast<REAL>(r.left), static_cast<REAL>(r.top),
                   static_cast<REAL>(w), static_cast<REAL>(h), cut);
        g.SetClip(&clipP);
        unsigned s = 0x9E3779B9u ^ static_cast<unsigned>(r.left * 131 + r.top * 977 + r.right * 31 + r.bottom);
        const auto rnd = [&s]() { s = s * 1664525u + 1013904223u; return s >> 9; };
        const int n = std::min(110, std::max(6, w * h / (density > 50 ? density : 50)));
        for (int i = 0; i < n; ++i) {
            const int x = r.left + static_cast<int>(rnd() % static_cast<unsigned>(w));
            const int y = r.top + static_cast<int>(rnd() % static_cast<unsigned>(h));
            SolidBrush b(Color(static_cast<BYTE>(5 + (rnd() % 11)), col.GetR(), col.GetG(), col.GetB()));
            g.FillRectangle(&b, x, y, 1 + static_cast<int>(rnd() % 2), 1);
        }
        for (int i = 0; i < 3; ++i) {
            const REAL x0 = static_cast<REAL>(r.left + 6 + static_cast<int>(rnd() % static_cast<unsigned>(std::max(1, w - 44))));
            const REAL y0 = static_cast<REAL>(r.top + 4 + static_cast<int>(rnd() % static_cast<unsigned>(h - 8)));
            Pen pen(Color(11, col.GetR(), col.GetG(), col.GetB()), 1.f);
            g.DrawLine(&pen, x0, y0, x0 + 24.f + static_cast<REAL>(rnd() % 30), y0 + 3.f);
        }
        g.ResetClip();
    }

    // Standard metal plate: shadow + frame + gradient fill + inner shade + noise
    void metal(Graphics& g, const Theme& T, const RECT& r, float cut, bool hot, int grungeDensity = 700) {
        RECT sh = r;
        OffsetRect(&sh, 0, 3);
        fillCG(g, sh, cut, Color(120, 0, 0, 0));
        fillCG(g, r, cut, C(T.rim));
        strokeCG(g, r, cut, C(T.rimHi, hot ? 215 : 120), 1.f);
        const RECT in = insetR(r, 2);
        fillCGV(g, in, cut - 1.5f, C(hot ? T.panelHotTop : T.panelTop), C(hot ? T.panelHotBot : T.panelBot));
        // Depth cue: inner shadow from the top + thin highlight on the bottom edge
        {
            GraphicsPath cp;
            addChamfer(cp, static_cast<REAL>(in.left), static_cast<REAL>(in.top),
                       static_cast<REAL>(in.right - in.left), static_cast<REAL>(in.bottom - in.top), cut - 1.5f);
            g.SetClip(&cp);
            const int shadowH = std::min(20, std::max(6, static_cast<int>(in.bottom - in.top) / 3));
            LinearGradientBrush shb(Point(in.left, in.top), Point(in.left, in.top + shadowH),
                                    Color(hot ? 70 : 130, 0, 0, 0), Color(0, 0, 0, 0));
            g.FillRectangle(&shb, in.left, in.top, in.right - in.left, shadowH);
            g.ResetClip();
            penLine(g, static_cast<REAL>(in.left) + cut, static_cast<REAL>(in.bottom) - 1.3f,
                    static_cast<REAL>(in.right) - cut, static_cast<REAL>(in.bottom) - 1.3f, C(T.rimHi, 95), 1.f);
        }
        strokeCG(g, in, cut - 1.5f, C(T.rimLo, 210), 1.f);
        grunge(g, in, cut - 1.5f, C(T.rimHi), grungeDensity);
    }

    // ------------------------------------------------------------------ painting
    void ensureBackbuffer(HDC ref, int w, int h) {
        if (memDc_ && bw_ == w && bh_ == h) return;
        if (memDc_) {
            if (oldBmp_) { SelectObject(memDc_, oldBmp_); oldBmp_ = nullptr; }
            if (bmp_) { DeleteObject(bmp_); bmp_ = nullptr; }
            DeleteDC(memDc_);
            memDc_ = nullptr;
        }
        bw_ = bh_ = 0;
        if (w <= 0 || h <= 0) return;

        HDC dc = CreateCompatibleDC(ref);
        if (!dc) return;
        BITMAPINFO bi{};
        bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bi.bmiHeader.biWidth = w;
        bi.bmiHeader.biHeight = -h;   // top-down
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        bi.bmiHeader.biCompression = BI_RGB;
        void* bits = nullptr;
        HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (!bmp) { DeleteDC(dc); return; }
        oldBmp_ = static_cast<HBITMAP>(SelectObject(dc, bmp));
        memDc_ = dc;
        bmp_ = bmp;
        bw_ = w;
        bh_ = h;
    }

    void paint(HDC hdc) {
        if (!rt_) return;
        RECT rc{};
        GetClientRect(hwnd_, &rc);
        ensureBackbuffer(hdc, rc.right, rc.bottom);

        const Theme& T = kThemes[style_];
        const Config c = rt_->snapshotProfile(selProfile_);
        const ::Status st = rt_->snapshotStatus();
        const uint32_t hero = rt_->heroId.load();
        const bool aimOn = rt_->aimEnabled.load();
        const bool ov = rt_->overlayVisible.load();

        Graphics g(memDc_ ? memDc_ : hdc);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(PixelOffsetModeHalf);
        g.SetCompositingQuality(CompositingQualityHighSpeed);
        g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
        // All layout is in logical 96 DPI units then scaled vectorially to the screen DPI (no bitmap stretch)
        if (scale_ != 1.f) g.ScaleTransform(scale_, scale_);

        // ---------- 1) gradient background + glows + background motifs (JINX spray / AKALI smoke)
        {
            LinearGradientBrush bg(Point(0, 0), Point(0, kH), C(T.bg0), C(T.bg1));
            g.FillRectangle(&bg, 0, 0, kW, kH);
            if (style_ == 0) {
                blob(g, 560.f, -40.f, 330.f, C(T.accent, 26));
                blob(g, -30.f, 430.f, 260.f, C(T.accent3, 22));
                blob(g, 620.f, 810.f, 300.f, C(T.accent2, 30));
                jinxBg(g, T);
            } else {
                blob(g, 520.f, -40.f, 340.f, C(T.accent, 26));
                blob(g, 30.f, 840.f, 340.f, C(T.accent2, 24));
                smokeBg(g, T);
            }
        }

        drawTitleBar(g, T);

        // ---- v4: sidebar (always visible)
        drawSidebar(g, T);

        // ---- v4: page content
        switch (page_) {
        case PG_AIM:
            drawStatus(g, T, st, hero);
            drawProfileField(g, T);
            drawAimRow(g, T, aimOn);
            drawToggleCard(g, T, rcTg_[0], L"FOV circle", L"", ov, hover_ == H_TG_OVERLAY);
            drawToggleCard(g, T, rcTg_[1], L"Angle mode", L"", c.angleMode, hover_ == H_TG_ANGLE);
            drawToggleCard(g, T, rcTg_[2], L"Wall check", L"", c.visibility, hover_ == H_TG_VIS);
            drawRadar(g, T, st);
            break;
        case PG_TUNING:
            drawTuning(g, T, c);
            drawSegmented(g, T, c.targetMode);
            drawPresets(g, T);
            drawSmallButton(g, T, rcSave_,    H_SAVE,    L"Save now",       false);
            drawSmallButton(g, T, rcReload_,  H_RELOAD,  L"Reload  (F9)",   false);
            drawSmallButton(g, T, rcDefault_, H_DEFAULTS, L"Reset profile", true);
            break;
        case PG_PROFILES:
            drawProfileField(g, T);
            drawSmallButton(g, T, rcExport_, H_EXPORT, L"Export profiles", false);
            drawSmallButton(g, T, rcImport_, H_IMPORT, L"Import profiles", false);
            break;
        case PG_HEALTH:
            drawHealthPage(g, T, st);
            break;
        case PG_ABOUT:
            drawAboutPage(g, T);
            break;
        default: break;
        }

        txt(g, L"X2 = aim  \u00B7  INSERT = GUI  \u00B7  F6 circle  \u00B7  F8 toggle  \u00B7  F9 reload  \u00B7  F7 exit  \u00B7  auto-save ON",
            RECT{ kM, 776, kW - kM, 792 }, 9.5f, false, C(style_ == 0 ? T.accent : T.accent2, 170), 1, true);

        if (popupOpen_) drawPopup(g, T);

        // ---- v4: toast (bottom center, above the footer)
        if (!toastText_.empty() && GetTickCount64() < toastUntil_) {
            const UINT col = toastOk_ ? T.ok : T.danger;
            RECT tr{ kM, 742, kW - kM, 770 };
            fillCG(g, tr, 9.f, C(T.panelHotTop));
            strokeCG(g, tr, 9.f, C(col, 200), 1.2f);
            txt(g, toastText_, tr, 11.f, true, C(col), 1, true);
        }

        if (memDc_) {
            BitBlt(hdc, 0, 0, rc.right, rc.bottom, memDc_, 0, 0, SRCCOPY);
        }
    }

    // ================================================================== v4 pages
    void drawSidebar(Graphics& g, const Theme& T) {
        const RECT rail{ kM, 60, kM + kSideW - 4, 64 + PG_COUNT * 46 + 2 };
        metal(g, T, rail, 12.f, false, 900);
        for (int i = 0; i < PG_COUNT; ++i) {
            const RECT& r = rcSide_[i];
            const bool on = (page_ == i);
            const bool hov = (hover_ == H_PAGE_BASE + i);
            if (on) {
                glowCG(g, r, 10.f, C(T.accent, 120), 5.f);
                fillCGH(g, r, 10.f, C(T.accent), C(T.accent2));
                strokeCG(g, r, 10.f, C(T.rimLo, 210), 1.2f);
            } else if (hov) {
                fillCG(g, r, 10.f, C(T.panelHotTop));
                strokeCG(g, r, 10.f, C(T.accent, 140), 1.f);
            }
            const Color ink = on ? C(T.aimInk) : C(hov ? T.text : T.textDim);
            // icon + label
            txt(g, kPageIcons[i], RECT{ r.left, r.top + 4, r.right, r.top + 24 }, 14.f, true, ink, 1);
            txt(g, kPageNames[i], RECT{ r.left, r.top + 22, r.right, r.bottom - 2 }, 8.5f, true, ink, 1, true);
        }
    }

    void drawRadar(Graphics& g, const Theme& T, const ::Status& st) {
        metal(g, T, rcRadar_, 14.f, false, 900);
        trimCG(g, rcRadar_, 14.f, C(T.accent, 160), C(T.accent3, 160));

        txt(g, L"LIVE TARGET RADAR", RECT{ rcRadar_.left + 16, rcRadar_.top + 8, rcRadar_.left + 200, rcRadar_.top + 24 },
            9.5f, true, C(T.muted), 0);
        ruleTicks(g, static_cast<REAL>(rcRadar_.left) + 150.f, static_cast<REAL>(rcRadar_.right) - 16.f,
                  static_cast<REAL>(rcRadar_.top) + 16.f, C(T.muted, 120));

        const FrameSnapshot fs = rt_->snapshotFrame();
        const bool fresh = fs.valid && (GetTickCount64() - fs.stamp) < 1500;

        const RECT area{ rcRadar_.left + 16, rcRadar_.top + 30, rcRadar_.right - 16, rcRadar_.bottom - 36 };
        const REAL cx = midX(area), cy = midY(area);
        const REAL rad = std::min(static_cast<REAL>(area.right - area.left), static_cast<REAL>(area.bottom - area.top)) * 0.5f - 8.f;

        // radar field
        fillCG(g, area, 10.f, C(T.groove, 220));
        strokeCG(g, area, 10.f, C(T.rimHi, 120), 1.f);
        {
            // FOV circle (scaled to the field)
            Pen p(C(T.accent, 170), 1.2f);
            REAL dash[2] = { 4.f, 3.f };
            p.SetDashPattern(dash, 2);
            g.DrawEllipse(&p, cx - rad, cy - rad, rad * 2.f, rad * 2.f);
            // crosshair
            Pen c2(C(T.muted, 120), 1.f);
            g.DrawLine(&c2, cx - 8.f, cy, cx + 8.f, cy);
            g.DrawLine(&c2, cx, cy - 8.f, cx, cy + 8.f);
        }

        if (!fresh || !st.attached) {
            txt(g, fs.valid ? (L"waiting for game data...") : L"no data - start Overwatch 2 in a match",
                area, 10.5f, false, C(T.muted), 1, true);
        } else {
            // map screen coords -> radar, using the FOV radius as the scale
            const float sw = 1920.f, sh = 1080.f; // reference
            const float sx = static_cast<float>(rad) / std::max(1.f, fs.fovRadiusPx);
            (void)sw; (void)sh;
            for (const auto& d : fs.dots) {
                if (d.target) continue;
                const REAL px = cx + (d.x - 960.f) * sx;
                const REAL py = cy + (d.y - 540.f) * sx;
                if (std::hypot(px - cx, py - cy) > rad) continue;
                const Color col = d.occluded ? C(T.danger, 150) : C(T.ok, 210);
                if (d.occluded) splatDot(g, px, py, 2.2f, col);
                else splatDot(g, px, py, 3.2f, col);
            }
            for (const auto& d : fs.dots) {
                if (!d.target) continue;
                const REAL px = cx + (d.x - 960.f) * sx;
                const REAL py = cy + (d.y - 540.f) * sx;
                glowCG(g, RECT{ static_cast<int>(px) - 6, static_cast<int>(py) - 6, static_cast<int>(px) + 6, static_cast<int>(py) + 6 }, 6.f, C(T.accent, 140), 6.f);
                splatDot(g, px, py, 4.6f, C(T.accent));
                splatDot(g, px, py, 1.6f, C(T.aimInk));
            }
        }

        // stats strip
        wchar_t buf[192];
        if (fresh) {
            swprintf_s(buf, L"%d entities  \u00B7  target %.1f m / %d HP  \u00B7  %.0f Hz  \u00B7  FOV r=%.0f px",
                       fs.entities, fs.targetDist, fs.targetHp, fs.loopHz, fs.fovRadiusPx);
        } else {
            swprintf_s(buf, L"no recent frame snapshot  \u00B7  entities %d", st.entities);
        }
        txt(g, buf, RECT{ rcRadar_.left + 16, rcRadar_.bottom - 30, rcRadar_.right - 16, rcRadar_.bottom - 8 },
            10.f, false, C(T.textDim), 0, true);
    }

    void drawPresets(Graphics& g, const Theme& T) {
        for (int i = 0; i < 4; ++i) {
            const RECT& r = rcPreset_[i];
            const bool hov = (hover_ == H_PRESET_BASE + i);
            metal(g, T, r, 9.f, hov, 1500);
            if (hov) strokeCG(g, r, 9.f, C(T.accent, 190), 1.2f);
            txt(g, kPresets[i].name, RECT{ r.left, r.top + 4, r.right, r.top + 22 }, 11.f, true,
                C(hov ? T.text : T.textDim), 1, true);
            txt(g, kPresets[i].hint, RECT{ r.left, r.top + 20, r.right, r.bottom - 2 }, 8.5f, false,
                C(T.muted), 1, true);
        }
    }

    void drawHealthPage(Graphics& g, const Theme& T, const ::Status& st) {
        const int CL = rcVerify_.left, CR = rcVerify_.right;
        const VerifyInfo vi = rt_->snapshotVerify();

        metal(g, T, RECT{ CL, 64, CR, 300 }, 14.f, false, 800);
        trimCG(g, RECT{ CL, 64, CR, 300 }, 14.f, C(T.accent, 160), C(T.accent3, 160));
        txt(g, L"OFFSET HEALTH", RECT{ CL + 16, 76, CL + 200, 92 }, 9.5f, true, C(T.muted), 0);
        ruleTicks(g, static_cast<REAL>(CL) + 140.f, static_cast<REAL>(CR) - 16.f, 84.f, C(T.muted, 120));

        const UINT scol = !vi.ran ? T.muted : (vi.ok ? T.ok : T.danger);
        const wchar_t* big = !vi.ran ? L"NOT CHECKED YET" : (vi.ok ? L"OFFSETS OK" : L"OFFSETS BROKEN");
        txt(g, big, RECT{ CL + 16, 98, CR - 16, 132 }, 18.f, true, C(scol), 0, true);

        wchar_t line[200];
        if (vi.ran) {
            swprintf_s(line, 200, L"%d OK  /  %d SUSPECT  /  %d FAIL%s%hs",
                       vi.okCount, vi.suspect, vi.fail,
                       vi.firstFail.empty() ? L"" : L"   -   first: ",
                       vi.firstFail.c_str());
        } else {
            swprintf_s(line, 200, L"Press RUN VERIFY to check the current offsets (needs the game running).");
        }
        txt(g, line, RECT{ CL + 16, 138, CR - 16, 162 }, 11.f, false, C(T.textDim), 0, true);

        if (st.attached) {
            wchar_t eb[96];
            swprintf_s(eb, 96, L"live: %d entities   %.0f Hz", st.entities, st.fps);
            txt(g, eb, RECT{ CL + 16, 172, CR - 16, 194 }, 10.f, false, C(T.textDim), 0, true);
        }

        drawSmallButton(g, T, rcVerify_, H_VERIFY, L"RUN VERIFY  (17 checks)", false);

        txt(g, L"ow2_offsets.exe --verify does the same from the console. update.bat = auto-fix + rebuild + verify.",
            RECT{ CL, 560, CR, 600 }, 10.f, false, C(T.muted), 0, true);
    }
    void drawAboutPage(Graphics& g, const Theme& T) {
        const int CL = rcVerify_.left, CR = rcVerify_.right;
        metal(g, T, RECT{ CL, 64, CR, 300 }, 14.f, false, 800);
        trimCG(g, RECT{ CL, 64, CR, 300 }, 14.f, C(T.accent, 160), C(T.accent3, 160));
        txt(g, L"ABOUT", RECT{ CL + 16, 76, CL + 120, 92 }, 9.5f, true, C(T.muted), 0);
        txt(g, L"Project OW AIM ASSIST  \u00B7  v4", RECT{ CL + 16, 96, CR - 16, 122 }, 15.f, true, C(T.text), 0, true);
        txt(g, L"build 2.26.0.1.156318  \u00B7  external  \u00B7  read-only  \u00B7  MIT",
            RECT{ CL + 16, 124, CR - 16, 146 }, 10.5f, false, C(T.textDim), 0, true);
        txt(g, L"ReadProcessMemory only - no DLL injection, no kernel driver, no writes to the game.",
            RECT{ CL + 16, 152, CR - 16, 172 }, 10.f, false, C(T.muted), 0, true);
        txt(g, L"Keys:  X2 hold aim  \u00B7  F6 FOV circle  \u00B7  F8 aim on/off  \u00B7  F9 reload  \u00B7  F7 exit  \u00B7  INSERT window",
            RECT{ CL + 16, 180, CR - 16, 200 }, 10.f, false, C(T.textDim), 0, true);
    }
    // ================================================================== decorative motifs
    void penLine(Graphics& g, REAL x0, REAL y0, REAL x1, REAL y1, const Color& c, float w) {
        Pen p(c, w);
        g.DrawLine(&p, x0, y0, x1, y1);
    }

    void crossX(Graphics& g, REAL cx, REAL cy, REAL r, const Color& c, float w) {
        Pen p(c, w);
        g.DrawLine(&p, cx - r, cy - r, cx + r, cy + r);
        g.DrawLine(&p, cx + r, cy - r, cx - r, cy + r);
    }

    void splatDot(Graphics& g, REAL cx, REAL cy, REAL r, const Color& c) {
        SolidBrush b(c);
        g.FillEllipse(&b, cx - r, cy - r, r * 2.f, r * 2.f);
    }

    // ================================================================== decorative motifs
    void dripV(Graphics& g, REAL x, REAL y, REAL len, REAL w, const Color& c) {
        SolidBrush b(c);
        g.FillRectangle(&b, x - w * 0.5f, y, w, len);
        g.FillEllipse(&b, x - w * 0.8f, y + len - w * 0.8f, w * 1.6f, w * 1.6f);
    }

    void boltShape(Graphics& g, REAL x, REAL y, REAL h, const Color& c, float w) {
        Pen p(c, w);
        p.SetLineJoin(LineJoinRound);
        PointF pts[4] = { PointF(x, y), PointF(x - 7.f, y + h * 0.45f), PointF(x + 1.f, y + h * 0.45f), PointF(x - 5.f, y + h) };
        g.DrawLines(&p, pts, 4);
    }

    void cloudScratch(Graphics& g, REAL x, REAL y, REAL s, const Color& c, float w) {
        Pen p(c, w);
        p.SetLineJoin(LineJoinRound);
        g.DrawArc(&p, x, y + s * 0.35f, s * 0.60f, s * 0.60f, 180.f, 180.f);
        g.DrawArc(&p, x + s * 0.38f, y, s * 0.70f, s * 0.80f, 180.f, 190.f);
        g.DrawArc(&p, x + s * 0.85f, y + s * 0.32f, s * 0.55f, s * 0.62f, 270.f, 180.f);
        g.DrawLine(&p, x, y + s * 0.65f, x + s * 1.40f, y + s * 0.65f);
    }

    // Jinx face: circle + X eyes + zigzag mouth
    void jinxSmiley(Graphics& g, REAL cx, REAL cy, REAL r, const Color& c) {
        Pen p(c, 1.3f);
        g.DrawEllipse(&p, cx - r, cy - r, r * 2.f, r * 2.f);
        crossX(g, cx - r * 0.38f, cy - r * 0.22f, r * 0.20f, c, 1.3f);
        crossX(g, cx + r * 0.38f, cy - r * 0.22f, r * 0.20f, c, 1.3f);
        PointF m[6] = { PointF(cx - r * 0.55f, cy + r * 0.30f), PointF(cx - r * 0.28f, cy + r * 0.56f),
                        PointF(cx - r * 0.08f, cy + r * 0.34f), PointF(cx + r * 0.14f, cy + r * 0.58f),
                        PointF(cx + r * 0.34f, cy + r * 0.34f), PointF(cx + r * 0.56f, cy + r * 0.50f) };
        g.DrawLines(&p, m, 6);
    }

    // Small skull (JINX) - used in the FOV circle card and the FOV slider thumb
    void skullIcon(Graphics& g, REAL cx, REAL cy, REAL r, const Color& c, const Color& eye) {
        SolidBrush b(c);
        g.FillEllipse(&b, cx - r, cy - r * 0.98f, r * 2.f, r * 1.86f);
        g.FillRectangle(&b, cx - r * 0.50f, cy + r * 0.50f, r * 1.0f, r * 0.60f);
        SolidBrush dk(eye);
        g.FillEllipse(&dk, cx - r * 0.66f, cy - r * 0.30f, r * 0.56f, r * 0.56f);
        g.FillEllipse(&dk, cx + r * 0.10f, cy - r * 0.30f, r * 0.56f, r * 0.56f);
        g.FillRectangle(&dk, cx - r * 0.13f, cy + r * 0.20f, r * 0.26f, r * 0.24f);
    }

    // Decorative dragon (AKALI): S body + small horned head
    void dragonScratch(Graphics& g, REAL x, REAL y, REAL len, const Color& col, float w, bool flip) {
        const REAL d = flip ? -1.f : 1.f;
        Pen p(col, w);
        p.SetLineJoin(LineJoinRound);
        p.SetStartCap(LineCapRound);
        p.SetEndCap(LineCapRound);
        g.DrawBezier(&p, x, y + 3.f, x + len * 0.22f * d, y + 13.f, x + len * 0.34f * d, y - 6.f, x + len * 0.55f * d, y + 6.f);
        g.DrawBezier(&p, x + len * 0.55f * d, y + 6.f, x + len * 0.72f * d, y + 15.f, x + len * 0.80f * d, y - 1.f, x + len * 0.90f * d, y + 3.f);
        const REAL hx = x + len * 0.93f * d, hy = y + 1.f;
        // Head: oval skull + snout + two horns + eye + whiskers
        SolidBrush hb(col);
        g.DrawBezier(&p, hx - 6.f * d, hy, hx + 2.f * d, hy - 6.f, hx + 12.f * d, hy - 3.f, hx + 14.f * d, hy + 1.f);
        g.DrawBezier(&p, hx + 14.f * d, hy + 1.f, hx + 9.f * d, hy + 5.f, hx + 3.f * d, hy + 6.f, hx - 4.f * d, hy + 4.f);
        g.FillEllipse(&hb, hx - 2.f, hy - 1.5f, 5.f, 5.f);
        g.DrawLine(&p, hx + 1.f * d, hy - 3.f, hx + 8.f * d, hy - 10.f);       // front horn
        g.DrawLine(&p, hx - 3.f * d, hy - 1.f, hx - 9.f * d, hy - 7.f);       // back horn
        g.DrawLine(&p, hx + 14.f * d, hy + 1.f, hx + 21.f * d, hy - 2.f);     // whisker
        g.DrawLine(&p, hx + 12.f * d, hy + 3.f, hx + 19.f * d, hy + 6.f);
    }

    // Dashed neon frame (AKALI / JINX)
    void dashFrame(Graphics& g, const RECT& r, float cut, const Color& c, float w = 1.4f) {
        if (r.right <= r.left || r.bottom <= r.top) return;
        GraphicsPath p;
        addChamfer(p, static_cast<REAL>(r.left) + 0.5f, static_cast<REAL>(r.top) + 0.5f,
                   static_cast<REAL>(r.right - r.left) - 1.f, static_cast<REAL>(r.bottom - r.top) - 1.f, cut);
        Pen pen(c, w);
        REAL dash[2] = { 4.5f, 3.f };
        pen.SetDashPattern(dash, 2);
        g.DrawPath(&pen, &p);
    }

    // Small electric sparks
    void sparkMark(Graphics& g, REAL x, REAL y, REAL s, const Color& c, float w = 1.3f) {
        Pen p(c, w);
        g.DrawLine(&p, x, y, x + s, y - s * 0.7f);
        g.DrawLine(&p, x, y, x + s * 0.9f, y + s * 0.35f);
        g.DrawLine(&p, x, y, x - s * 0.5f, y + s * 0.8f);
    }

    // Shark grin + X eyes (JINX) - "graffiti teeth"
    void sharkGrin(Graphics& g, REAL cx, REAL cy, REAL w, const Color& c) {
        const REAL h = w * 0.5f;
        crossX(g, cx - w * 0.38f, cy - h * 0.58f, w * 0.14f, c, 1.4f);
        crossX(g, cx + w * 0.38f, cy - h * 0.58f, w * 0.14f, c, 1.4f);
        // Upper mouth line (arc)
        Pen p(c, 1.5f);
        p.SetLineJoin(LineJoinRound);
        g.DrawBezier(&p, cx - w, cy - h * 0.05f, cx - w * 0.4f, cy + h * 0.55f, cx + w * 0.4f, cy + h * 0.55f, cx + w, cy - h * 0.05f);
        // Zigzag teeth
        const int n = 5;
        PointF teeth[12];
        for (int i = 0; i <= n * 2; ++i) {
            const REAL t = static_cast<REAL>(i) / static_cast<REAL>(n * 2);
            const REAL x = cx - w + t * w * 2.f;
            const REAL bow = h * 0.42f * (1.f - (2.f * t - 1.f) * (2.f * t - 1.f));   // mouth curve
            const REAL y = cy + bow - ((i % 2 == 0) ? 0.f : h * 0.42f);
            teeth[i] = PointF(x, y);
        }
        g.DrawLines(&p, teeth, 12);
    }

    // Small bomb doodle
    void bombDoodle(Graphics& g, REAL cx, REAL cy, REAL r, const Color& c) {
        Pen p(c, 1.4f);
        g.DrawEllipse(&p, cx - r, cy - r, r * 2.f, r * 2.f);
        g.DrawLine(&p, cx + r * 0.7f, cy - r * 0.7f, cx + r * 1.5f, cy - r * 1.45f);
        splatDot(g, cx + r * 1.75f, cy - r * 1.65f, 1.6f, c);
        splatDot(g, cx - r * 0.35f, cy - r * 0.1f, r * 0.22f, c);
    }

    // Oni mask (AKALI): horns + angry brows + eyes + fangs
    void oniMask(Graphics& g, REAL cx, REAL cy, REAL s, const Color& c) {
        Pen p(c, 1.4f);
        p.SetLineJoin(LineJoinRound);
        // Face
        g.DrawBezier(&p, cx - s, cy - s * 0.45f, cx - s * 1.05f, cy + s * 0.55f, cx - s * 0.4f, cy + s, cx, cy + s);
        g.DrawBezier(&p, cx + s, cy - s * 0.45f, cx + s * 1.05f, cy + s * 0.55f, cx + s * 0.4f, cy + s, cx, cy + s);
        // Horns
        g.DrawLine(&p, cx - s * 0.55f, cy - s * 0.55f, cx - s * 0.85f, cy - s * 1.35f);
        g.DrawLine(&p, cx + s * 0.55f, cy - s * 0.55f, cx + s * 0.85f, cy - s * 1.35f);
        // Angry brows
        g.DrawLine(&p, cx - s * 0.72f, cy - s * 0.28f, cx - s * 0.14f, cy + s * 0.02f);
        g.DrawLine(&p, cx + s * 0.72f, cy - s * 0.28f, cx + s * 0.14f, cy + s * 0.02f);
        // Eyes
        splatDot(g, cx - s * 0.40f, cy + s * 0.12f, s * 0.12f, c);
        splatDot(g, cx + s * 0.40f, cy + s * 0.12f, s * 0.12f, c);
        // Fanged mouth
        g.DrawLine(&p, cx - s * 0.48f, cy + s * 0.52f, cx + s * 0.48f, cy + s * 0.52f);
        g.DrawLine(&p, cx - s * 0.26f, cy + s * 0.52f, cx - s * 0.26f, cy + s * 0.82f);
        g.DrawLine(&p, cx + s * 0.26f, cy + s * 0.52f, cx + s * 0.26f, cy + s * 0.82f);
    }

    // Slanted kunai head (for the dropdown)
    void kunaiArrow(Graphics& g, REAL cx, REAL cy, bool open, const Color& c) {
        if (open) {
            penLine(g, cx - 5.f, cy + 2.5f, cx + 1.f, cy - 3.f, c, 1.8f);
            penLine(g, cx + 1.f, cy - 3.f, cx + 6.f, cy + 1.5f, c, 1.8f);
            penLine(g, cx + 1.f, cy - 3.f, cx + 1.f, cy - 6.5f, c, 1.2f);
        } else {
            // Slanted kunai head pointing down
            PointF k[4] = { PointF(cx - 5.f, cy - 3.f), PointF(cx + 3.f, cy - 1.f), PointF(cx + 6.f, cy + 4.5f), PointF(cx - 2.f, cy + 2.5f) };
            SolidBrush b(c);
            g.FillPolygon(&b, k, 4);
            penLine(g, cx - 4.f, cy - 3.5f, cx - 8.f, cy - 6.f, c, 1.4f);
        }
    }

    // Decoration: background smoke (AKALI)
    void smokeBg(Graphics& g, const Theme& T) {
        struct Sw { REAL x, y, w, h; };
        static const Sw kS[5] = {
            { -70.f, 110.f, 310.f, 150.f }, { 420.f, 290.f, 290.f, 190.f }, { -50.f, 610.f, 270.f, 170.f },
            { 380.f, 690.f, 310.f, 150.f }, { 130.f, 410.f, 210.f, 110.f }
        };
        for (int i = 0; i < 5; ++i) {
            Pen p(C(T.accent, static_cast<BYTE>(11 + (i % 3) * 4)), 26.f);
            p.SetStartCap(LineCapRound);
            p.SetEndCap(LineCapRound);
            g.DrawBezier(&p, kS[i].x, kS[i].y, kS[i].x + kS[i].w * 0.42f, kS[i].y - kS[i].h,
                         kS[i].x + kS[i].w * 0.58f, kS[i].y + kS[i].h, kS[i].x + kS[i].w, kS[i].y);
        }
    }

    // Background spray (JINX)
    void jinxBg(Graphics& g, const Theme& T) {
        for (int i = 0; i < 12; ++i) {
            const REAL x = 14.f + static_cast<REAL>((i * 137) % 570);
            const REAL y = 64.f + static_cast<REAL>((i * 211) % 720);
            crossX(g, x, y, 3.f + static_cast<REAL>(i % 3), C(i % 3 == 0 ? T.accent : (i % 3 == 1 ? T.accent3 : T.accent2), 36), 1.4f);
        }
        for (int i = 0; i < 18; ++i) {
            const REAL x = 10.f + static_cast<REAL>((i * 173) % 580);
            const REAL y = 58.f + static_cast<REAL>((i * 97) % 730);
            splatDot(g, x, y, 1.f + static_cast<REAL>(i % 4) * 0.6f, C(i % 2 ? T.accent : T.accent3, 60));
        }
    }

    // Slider thumb - AKALI: kunai (ring + blade)
    void drawKunai(Graphics& g, const Theme& T, REAL tx, REAL cy, bool hov) {
        if (hov) blob(g, tx + 2.f, cy, 15.f, C(T.accent, 120));
        Pen ring(C(0x081310, 235), 2.2f);
        g.DrawEllipse(&ring, tx - 11.f, cy - 4.2f, 8.4f, 8.4f);
        Pen ringHi(C(0xCFF0E5), 1.1f);
        g.DrawEllipse(&ringHi, tx - 11.f, cy - 4.2f, 8.4f, 8.4f);
        PointF blade[4] = { PointF(tx - 3.f, cy - 5.6f), PointF(tx + 12.f, cy), PointF(tx - 3.f, cy + 5.6f), PointF(tx - 5.5f, cy) };
        GraphicsPath p;
        p.AddPolygon(blade, 4);
        LinearGradientBrush br(PointF(tx - 4.f, cy - 6.f), PointF(tx + 10.f, cy + 6.f), C(0xF2FFF9), C(0x8FD9C2));
        g.FillPath(&br, &p);
        Pen edge(C(T.rimLo, 210), 0.9f);
        g.DrawPath(&edge, &p);
        if (hov) {
            Pen hi(C(0xFFFFFF, 150), 0.9f);
            g.DrawLine(&hi, tx - 1.f, cy - 3.2f, tx + 8.f, cy - 0.6f);
        }
    }

    // Slider thumb - JINX: bullet (gradient body + pink tip)
    void drawBullet(Graphics& g, const Theme& T, REAL tx, REAL cy, bool hov) {
        if (hov) blob(g, tx, cy, 14.f, C(T.accent, 120));
        RECT body{ static_cast<int>(tx) - 10, static_cast<int>(cy) - 4, static_cast<int>(tx) + 2, static_cast<int>(cy) + 4 };
        fillCGH(g, body, 3.f, C(T.accent), C(T.accent2));
        PointF nose[3] = { PointF(tx + 2.f, cy - 4.f), PointF(tx + 11.f, cy), PointF(tx + 2.f, cy + 4.f) };
        SolidBrush nb(C(T.accent3));
        g.FillPolygon(&nb, nose, 3);
        Pen edge(C(T.rimLo, 200), 0.9f);
        g.DrawPolygon(&edge, nose, 3);
        if (hov) {
            Pen hi(C(0xFFFFFF, 150), 0.9f);
            g.DrawLine(&hi, tx - 8.f, cy - 1.6f, tx + 1.f, cy - 1.6f);
        }
    }

    // Gradient text (JINX title)
    void txtGrad(Graphics& g, const std::wstring& s, const RECT& r, float px, bool bold,
                 const Color& c1, const Color& c2, int align = 0, bool ell = false) {
        if (s.empty()) return;
        Font* f = getFont(px, bold);
        if (!f) return;
        const StringFormat* sf = (align == 1) ? (ell ? sfCE_.get() : sfC_.get())
                                              : (align == 2 ? (ell ? sfRE_.get() : sfR_.get())
                                                            : (ell ? sfLE_.get() : sfL_.get()));
        LinearGradientBrush br(Point(r.left, 0), Point(r.right, 0), c1, c2);
        g.DrawString(s.c_str(), static_cast<INT>(s.size()), f, toRectF(r), sf, &br);
    }

    // ================================================================== chrome
    void drawTitleBar(Graphics& g, const Theme& T) {
        // ---- Logo (chamfered shield + crosshair)
        RECT lg{ kM, 11, kM + 30, 41 };
        glowCG(g, lg, 7.f, C(T.accent, 120), 7.f);
        fillCGV(g, lg, 7.f, C(T.accent), C(T.accent2));
        strokeCG(g, lg, 7.f, C(T.rimLo, 220), 1.3f);
        {
            Pen pen(C(T.aimInk, 245), 2.0f);
            const REAL cx = midX(lg), cy = midY(lg);
            g.DrawEllipse(&pen, cx - 5.8f, cy - 5.8f, 11.6f, 11.6f);
            g.DrawLine(&pen, cx - 10.5f, cy, cx - 6.4f, cy);
            g.DrawLine(&pen, cx + 6.4f, cy, cx + 10.5f, cy);
            g.DrawLine(&pen, cx, cy - 10.5f, cx, cy - 6.4f);
            g.DrawLine(&pen, cx, cy + 6.4f, cx, cy + 10.5f);
            // Slanted kunai blade piercing the ring (crosshair-kunai)
            Pen blade(C(T.aimInk, 230), 2.2f);
            g.DrawLine(&blade, cx + 2.f, cy - 2.f, cx + 10.5f, cy - 10.5f);
        }

        // ---- Title: JINX gradient cyan->pink - AKALI bright emerald with soft glow
        if (style_ == 0) {
            txtGrad(g, L"Project OW AIM ASSIST", RECT{ 52, 6, 300, 28 }, 15.f, true, C(T.accent), C(T.accent3), 0, true);
        } else {
            txt(g, L"Project OW AIM ASSIST", RECT{ 51, 7, 300, 29 }, 15.f, true, C(T.accent, 70), 0, true);
            txt(g, L"Project OW AIM ASSIST", RECT{ 52, 6, 300, 28 }, 15.f, true, C(T.accent), 0, true);
        }
        txt(g, L"Overwatch 2  \u00B7  external  \u00B7  read-only  \u00B7  v4.0",
            RECT{ 52, 27, 300, 43 }, 9.5f, false, C(T.textDim, 225), 0, true);

        // ---- Character motif (between title and theme switch)
        if (style_ == 0) {
            boltShape(g, 287.f, 8.f, 34.f, C(T.accent3, 235), 2.4f);
            crossX(g, 300.f, 15.f, 4.f, C(T.accent, 210), 1.7f);
            crossX(g, 313.f, 37.f, 3.f, C(T.accent3, 190), 1.5f);
            cloudScratch(g, 310.f, 21.f, 20.f, C(T.accent, 110), 1.4f);
            splatDot(g, 296.f, 41.f, 1.8f, C(T.accent2, 200));
            splatDot(g, 322.f, 12.f, 1.4f, C(T.accent3, 200));
            sparkMark(g, 344.f, 22.f, 6.f, C(T.accent, 200));
        } else {
            if (markFontBig_ && T.glyph[0]) {
                SolidBrush gb(C(T.accent, 70));
                g.DrawString(T.glyph, -1, markFontBig_.get(), PointF(247.f, 3.f), &gb);
                SolidBrush gb2(C(T.accent, 240));
                g.DrawString(T.glyph, -1, markFontBig_.get(), PointF(246.f, 2.f), &gb2);
            }
            penLine(g, 318.f, 45.f, 344.f, 7.f, C(T.accent3, 240), 2.6f);
            penLine(g, 322.f, 49.f, 330.f, 36.f, C(T.accent3, 130), 1.2f);
            splatDot(g, 349.f, 12.f, 2.0f, C(T.accent3, 230));
            splatDot(g, 341.f, 22.f, 1.2f, C(T.accent3, 190));
            Pen ring(C(T.accent, 150), 1.6f);
            g.DrawEllipse(&ring, 348.f, 26.f, 8.f, 8.f);
        }

        // ---- Theme switch (JINX | AKALI)
        metal(g, T, rcStyleBox_, 13.f, false, 4000);
        for (int i = 0; i < 2; ++i) {
            const Theme& TT = kThemes[i];
            const RECT& r = rcStyle_[i];
            const bool on = (style_ == i);
            const bool hov = (hover_ == (i == 0 ? H_STYLE_JINX : H_STYLE_AKALI));
            if (on) {
                glowCG(g, r, 11.f, C(i == 0 ? TT.accent3 : TT.accent, 130), 6.f);
                if (i == 0) fillCGH(g, r, 11.f, C(0xFF3FA8), C(0xD8339A));
                else        fillCGV(g, r, 11.f, C(0x4FEAB0), C(TT.accent2));
                strokeCG(g, r, 11.f, C(TT.rimLo, 220), 1.4f);
            } else if (hov) {
                fillCG(g, r, 11.f, C(TT.panelHotTop));
            }
            splatDot(g, static_cast<REAL>(r.left) + 12.f, midY(r), 2.8f,
                     C(i == 0 ? TT.accent3 : TT.accent, on ? 255 : 170));
            if (on && i == 1) {
                // Small dragon horns above the dot (AKALI crest)
                penLine(g, static_cast<REAL>(r.left) + 9.f, midY(r) - 3.f, static_cast<REAL>(r.left) + 6.5f, midY(r) - 8.5f, C(TT.aimInk, 210), 1.3f);
                penLine(g, static_cast<REAL>(r.left) + 15.f, midY(r) - 3.f, static_cast<REAL>(r.left) + 17.5f, midY(r) - 8.5f, C(TT.aimInk, 210), 1.3f);
            }
            txt(g, TT.key, RECT{ r.left + 21, r.top, r.right - 2, r.bottom }, 10.f, true,
                on ? C(TT.aimInk) : C(hov ? T.text : T.muted), 0, false);
        }
        if (style_ == 0) {
            // Paint dripping from the selected chip (JINX)
            dripV(g, static_cast<REAL>(rcStyle_[0].left) + 18.f, static_cast<REAL>(rcStyle_[0].bottom) - 1.f, 7.f, 2.4f, C(T.accent3, 225));
            dripV(g, static_cast<REAL>(rcStyle_[0].left) + 40.f, static_cast<REAL>(rcStyle_[0].bottom) - 1.f, 4.f, 2.0f, C(T.accent3, 205));
        }

        // ---- Window buttons (minimize / close)
        {
            const bool hov = hover_ == H_MIN, pr = pressed_ == H_MIN;
            if (hov || pr) fillCG(g, rcMin_, 8.f, C(T.panelHotTop, pr ? 240 : 200));
            penLine(g, midX(rcMin_) - 5.f, midY(rcMin_) + 1.f, midX(rcMin_) + 5.f, midY(rcMin_) + 1.f, C(T.textDim, 235), 1.8f);
        }
        {
            const bool hov = hover_ == H_CLOSE, pr = pressed_ == H_CLOSE;
            if (hov || pr) fillCG(g, rcClose_, 8.f, C(T.danger, pr ? 110 : 70));
            crossX(g, midX(rcClose_), midY(rcClose_), 4.6f, hov ? C(T.danger) : C(T.textDim, 235), 1.8f);
        }
        // Thin divider line
        penLine(g, 0.f, static_cast<REAL>(kTitleH) + 0.5f, static_cast<REAL>(kW), static_cast<REAL>(kTitleH) + 0.5f,
                C(T.rimHi, 60), 1.f);
    }

    void drawStatus(Graphics& g, const Theme& T, const ::Status& st, uint32_t hero) {
        metal(g, T, rcStatus_, 12.f, false, 650);
        trimCG(g, rcStatus_, 12.f, C(T.accent, 160), C(T.accent3, 160));

        // ---- Status card decorations per theme
        if (style_ == 0) {
            penLine(g, static_cast<REAL>(rcStatus_.right) - 196.f, static_cast<REAL>(rcStatus_.top) + 5.f,
                    static_cast<REAL>(rcStatus_.right) - 168.f, static_cast<REAL>(rcStatus_.top) + 5.f, C(T.accent, 180), 2.f);
            penLine(g, static_cast<REAL>(rcStatus_.right) - 160.f, static_cast<REAL>(rcStatus_.top) + 5.f,
                    static_cast<REAL>(rcStatus_.right) - 132.f, static_cast<REAL>(rcStatus_.top) + 5.f, C(T.accent3, 180), 2.f);
            dripV(g, 92.f, static_cast<REAL>(rcStatus_.top), 12.f, 3.f, C(T.accent, 150));
            dripV(g, 126.f, static_cast<REAL>(rcStatus_.top), 6.f, 2.2f, C(T.accent3, 140));
            dripV(g, 430.f, static_cast<REAL>(rcStatus_.top), 9.f, 2.4f, C(T.accent3, 130));
            sharkGrin(g, static_cast<REAL>(rcStatus_.right) - 104.f, static_cast<REAL>(rcStatus_.top) + 36.f, 14.f, C(T.accent3, 190));
            crossX(g, static_cast<REAL>(rcStatus_.left) + 300.f, static_cast<REAL>(rcStatus_.top) + 14.f, 3.f, C(T.accent, 150), 1.3f);
            bombDoodle(g, static_cast<REAL>(rcStatus_.left) + 318.f, static_cast<REAL>(rcStatus_.top) + 44.f, 4.5f, C(T.accent, 180));
        } else {
            dashFrame(g, insetR(rcStatus_, 4), 9.f, C(T.accent, 140));
            dragonScratch(g, static_cast<REAL>(rcStatus_.left) + 296.f, static_cast<REAL>(rcStatus_.top) + 30.f, 104.f, C(T.accent, 80), 1.5f, false);
            cloudScratch(g, static_cast<REAL>(rcStatus_.left) + 420.f, static_cast<REAL>(rcStatus_.top) + 8.f, 16.f, C(T.accent, 80), 1.2f);
            oniMask(g, static_cast<REAL>(rcStatus_.right) - 104.f, static_cast<REAL>(rcStatus_.top) + 35.f, 9.5f, C(T.accent, 125));
        }

        const bool att = st.attached;
        const bool ok = st.offsetsOk;
        const UINT dotC = !att ? T.muted : (!ok ? T.danger : T.ok);

        const REAL dx = static_cast<REAL>(rcStatus_.left) + 24.f;
        const REAL dy = static_cast<REAL>(rcStatus_.top) + 21.f;
        if (att && ok) {
            blob(g, dx, dy, 14.f, C(T.ok, 170));
            blob(g, dx, dy, 8.f, C(T.ok, 230));
        }
        splatDot(g, dx, dy, 4.2f, C(dotC));

        const wchar_t* state = !att ? L"WAITING FOR GAME" : (!ok ? L"OFFSETS NOT CONFIGURED" : L"ATTACHED");
        txt(g, state, RECT{ rcStatus_.left + 42, rcStatus_.top + 9, rcStatus_.right - 172, rcStatus_.top + 28 },
            13.f, true, C((att && !ok) ? T.danger : T.text), 0, true);

        std::wstring l2;
        if (!att) {
            l2 = L"Start Overwatch 2 and join a match.";
        } else if (!ok) {
            l2 = L"Run ow2_offsets --verify, then AUTO UPDATE.";
        } else {
            wchar_t b[160];
            if (st.hasTarget)
                swprintf_s(b, L"Loop %.0f Hz  \u00B7  Entities %d  \u00B7  Target %.1f  /  %d HP",
                           st.fps, st.entities, st.targetDist, st.targetHealth);
            else
                swprintf_s(b, L"Loop %.0f Hz  \u00B7  Entities %d  \u00B7  no target",
                           st.fps, st.entities);
            l2 = b;
        }
        txt(g, l2, RECT{ rcStatus_.left + 42, rcStatus_.top + 28, rcStatus_.right - 150, rcStatus_.top + 44 },
            10.5f, false, C(T.textDim, 235), 0, true);

        if (!st.message.empty()) {
            txt(g, toWide(st.message),
                RECT{ rcStatus_.left + 42, rcStatus_.top + 46, rcStatus_.right - 20, rcStatus_.top + 61 },
                10.f, false, C(T.muted), 0, true);
        }

        // ---- Current hero badge (right side of the card)
        const std::wstring hn = hero ? toWide(heroes::nameOf(hero)) : std::wstring(L"no hero");
        const float tw = textW(g, hn, 10.5f, true);
        int bw = static_cast<int>(tw) + 24;
        if (bw < 58) bw = 58;
        if (bw > 150) bw = 150;
        RECT hb{ rcStatus_.right - 16 - bw, rcStatus_.top + 10, rcStatus_.right - 16, rcStatus_.top + 34 };
        fillCG(g, hb, 6.f, C(T.panelHotTop, 240));
        strokeCG(g, hb, 6.f, C(hero ? T.accent : T.rimHi, hero ? 190 : 160), 1.f);
        txt(g, hn, hb, 10.5f, true, C(hero ? T.accent : T.text, 240), 1, true);
    }

    void drawProfileField(Graphics& g, const Theme& T) {
        const int PL = rcProfile_.left, PR = rcProfile_.right;
        txt(g, L"TARGET PROFILE", RECT{ PL, 134, PL + 150, 148 }, 9.5f, true, C(T.muted), 0);
        ruleTicks(g, static_cast<REAL>(PL) + 96.f, static_cast<REAL>(PR) - 164.f, 141.f, C(T.muted, 120));
        txt(g, L"auto-follows the hero in game", RECT{ PL, 134, PR, 148 }, 9.5f, false, C(T.muted, 190), 2);

        const bool hov = (hover_ == H_PROFILE) || (pressed_ == H_PROFILE) || popupOpen_;
        metal(g, T, rcProfile_, 10.f, hov, 900);
        trimCG(g, rcProfile_, 10.f, C(T.accent, hov ? 210 : 160), C(T.accent3, hov ? 210 : 160));
        if (hov) {
            glowCG(g, rcProfile_, 10.f, C(T.accent, 110), 5.f);
            strokeCG(g, rcProfile_, 10.f, C(T.accent, 190), 1.2f);
        }

        const uint32_t id = selProfile_;
        const std::wstring name = (id == 0) ? std::wstring(L"Default \u2014 all heroes")
                                            : toWide(heroes::nameOf(id));
        txt(g, name, RECT{ rcProfile_.left + 16, rcProfile_.top, rcProfile_.right - 96, rcProfile_.bottom },
            13.f, true, C(T.text), 0, true);
        if (id != 0) {
            wchar_t hx[16];
            swprintf_s(hx, L"0x%04X", id);
            txt(g, hx, RECT{ rcProfile_.right - 84, rcProfile_.top, rcProfile_.right - 36, rcProfile_.bottom },
                11.f, false, C(T.textDim), 2);
        }
        {
            const Color cc = popupOpen_ ? C(T.accent) : C(T.textDim, 235);
            kunaiArrow(g, static_cast<REAL>(rcProfile_.right) - 24.f, midY(rcProfile_) + 1.f, popupOpen_, cc);
        }
    }

    void drawAimRow(Graphics& g, const Theme& T, bool aimOn) {
        // ---------- AIM ASSIST (main button - chamfered plate)
        {
            const RECT& r = rcAim_;
            const bool hov = hover_ == H_AIM;
            const bool pr  = pressed_ == H_AIM;
            Color ink = C(T.aimInk), dim = C(T.aimInk, 205), icon = C(T.aimInk, 245);

            if (aimOn) {
                glowCG(g, r, 12.f, C(style_ == 0 ? T.accent3 : T.accent, 130), 8.f);
                if (style_ == 0) fillCGH3(g, r, 12.f, C(T.aimA), C(T.aimB), C(T.aimC));
                else             fillCGV(g, r, 12.f, C(T.aimA), C(T.aimB));
                if (style_ == 0) {
                    // Small white splatters + spark (JINX chaos)
                    crossX(g, static_cast<REAL>(r.right) - 96.f, static_cast<REAL>(r.top) + 15.f, 3.f, Color(205, 255, 255, 255), 1.6f);
                    crossX(g, static_cast<REAL>(r.left) + 212.f, static_cast<REAL>(r.bottom) - 13.f, 2.4f, Color(150, 255, 255, 255), 1.4f);
                    dripV(g, static_cast<REAL>(r.left) + 172.f, static_cast<REAL>(r.top), 8.f, 2.2f, Color(115, 255, 255, 255));
                    sparkMark(g, static_cast<REAL>(r.left) - 3.f, static_cast<REAL>(r.top) + 8.f, 7.f, C(T.accent, 230), 1.4f);
                    sparkMark(g, static_cast<REAL>(r.right) + 1.f, static_cast<REAL>(r.bottom) - 10.f, 6.f, C(T.accent3, 220), 1.3f);
                } else {
                    // Top highlight (shiny metal edge)
                    penLine(g, static_cast<REAL>(r.left) + 10.f, static_cast<REAL>(r.top) + 2.5f,
                            static_cast<REAL>(r.right) - 10.f, static_cast<REAL>(r.top) + 2.5f, Color(130, 255, 255, 255), 1.2f);
                }
                strokeCG(g, r, 12.f, C(T.rimLo, 230), 1.6f);
                if (hov) fillCG(g, r, 12.f, Color(26, 255, 255, 255));
                if (pr)  fillCG(g, r, 12.f, Color(46, 0, 0, 0));
            } else {
                metal(g, T, r, 12.f, hov, 500);
                if (hov) { glowCG(g, r, 12.f, C(T.accent, 100), 5.f); strokeCG(g, r, 12.f, C(T.accent, 200), 1.2f); }
                if (pr)  fillCG(g, r, 12.f, Color(46, 0, 0, 0));
                ink = C(hov ? T.text : T.textDim);
                dim = C(T.muted);
                icon = C(T.muted);
            }

            // Power icon
            {
                Pen pen(icon, 2.0f);
                const REAL cx = static_cast<REAL>(r.left) + 30.f, cy = midY(r);
                g.DrawArc(&pen, cx - 7.f, cy - 8.f, 14.f, 14.f, -55.f, 290.f);
                g.DrawLine(&pen, cx, cy - 9.f, cx, cy - 2.f);
            }

            txt(g, aimOn ? L"AIM ASSIST  \u00B7  ON" : L"AIM ASSIST  \u00B7  OFF",
                RECT{ r.left + 50, r.top, r.right - 64, r.bottom }, 14.f, true, ink, 0, true);
            txt(g, L"F8", RECT{ r.right - 60, r.top, r.right - 14, r.bottom }, 10.5f, true, dim, 2);
        }

        // ---------- EXIT (F7) - dark crimson plate
        {
            const RECT& r = rcExit_;
            const bool hov = hover_ == H_EXIT;
            const bool pr  = pressed_ == H_EXIT;
            if (hov) glowCG(g, r, 12.f, C(T.exitRim, 130), 7.f);
            RECT sh = r;
            OffsetRect(&sh, 0, 3);
            fillCG(g, sh, 12.f, Color(120, 0, 0, 0));
            fillCG(g, r, 12.f, C(T.exitRim, 235));
            const RECT in = insetR(r, 2);
            fillCGV(g, in, 10.f, C(T.exitTop), C(T.exitBot));
            strokeCG(g, in, 10.f, C(0x0A0304, 210), 1.f);
            grunge(g, in, 10.f, C(T.exitRim), 380);
            if (style_ == 0) {
                crossX(g, static_cast<REAL>(r.right) - 21.f, midY(r) - 1.f, 7.f, C(0x1E070B, 220), 2.4f);
                crossX(g, static_cast<REAL>(r.left) + 20.f, static_cast<REAL>(r.bottom) - 12.f, 5.f, C(T.exitRim, 120), 1.6f);
            } else {
                penLine(g, static_cast<REAL>(r.left) + 12.f, static_cast<REAL>(r.top) + 9.f,
                        static_cast<REAL>(r.left) + 42.f, static_cast<REAL>(r.top) + 7.f, C(T.exitRim, 90), 1.2f);
            }
            if (pr) fillCG(g, r, 12.f, Color(56, 0, 0, 0));
            strokeCG(g, r, 12.f, C(hov ? T.exitInk : T.exitRim, hov ? 220 : 140), 1.f);
            txt(g, L"EXIT", RECT{ r.left, r.top + 2, r.right, r.top + 28 }, 13.5f, true, C(T.exitInk), 1);
            txt(g, L"F7",   RECT{ r.left, r.top + 25, r.right, r.bottom - 2 }, 9.5f, true, C(T.exitInk, 220), 1);
        }
    }

    void drawToggleCard(Graphics& g, const Theme& T, const RECT& r, const wchar_t* label,
                        const wchar_t* key, bool on, bool hov) {
        metal(g, T, r, 10.f, hov, 600);
        if (hov) strokeCG(g, r, 10.f, C(T.accent, 170), 1.2f);

        const std::wstring lbl = key[0] ? (std::wstring(label) + L"  (" + key + L")") : std::wstring(label);
        txt(g, lbl, RECT{ r.left + 16, r.top, r.right - 66, r.bottom }, 12.f, true, C(T.text), 0, true);
        if (style_ == 0 && key[0]) {
            // Small spray (JINX) on the corner
            const REAL sx = static_cast<REAL>(r.left) + 16.f + textW(g, lbl, 12.f, true) + 16.f;
            skullIcon(g, sx, midY(r), 7.5f, C(T.accent2, 225), C(T.panelTop));
        }

        // Toggle switch (Switch)
        const int sw = 46, sh = 24;
        RECT sr{ r.right - 16 - sw, static_cast<int>(midY(r)) - sh / 2, r.right - 16, static_cast<int>(midY(r)) + sh / 2 };
        if (on) {
            glowCG(g, sr, 12.f, C(T.accent, 130), 5.f);
            fillCGH(g, sr, 12.f, C(T.accent), C(T.accent2));
            strokeCG(g, sr, 12.f, C(T.rimLo, 210), 1.2f);
        } else {
            fillCGV(g, sr, 12.f, C(T.groove), C(T.grooveHi, 170));
            strokeCG(g, sr, 12.f, C(T.rimHi, 150), 1.f);
        }
        const REAL kx = on ? static_cast<REAL>(sr.right) - 12.5f : static_cast<REAL>(sr.left) + 12.5f;
        const REAL ky = midY(sr);
        if (on) blob(g, kx, ky, 13.f, C(T.accent, 120));
        splatDot(g, kx, ky + 1.2f, 9.2f, Color(80, 0, 0, 0));
        SolidBrush kb(on ? C(0xF4FFFA) : C(0x7E8F98));
        g.FillEllipse(&kb, kx - 8.2f, ky - 8.2f, 16.4f, 16.4f);
        if (on) {
            Pen ring(C(T.aimInk, 130), 1.3f);
            g.DrawEllipse(&ring, kx - 8.2f, ky - 8.2f, 16.4f, 16.4f);
        }
    }

    void drawTuning(Graphics& g, const Theme& T, const Config& c) {
        metal(g, T, rcTune_, 14.f, false, 900);
        trimCG(g, rcTune_, 14.f, C(T.accent, 160), C(T.accent3, 160));
        // Accent stripes in the two bottom corners of the plate (industrial touch)
        hazardStripes(g, RECT{ rcTune_.left + 18, rcTune_.bottom - 13, rcTune_.left + 92, rcTune_.bottom - 6 },
                      C(style_ == 0 ? T.accent3 : T.accent, 75));
        hazardStripes(g, RECT{ rcTune_.right - 92, rcTune_.bottom - 13, rcTune_.right - 18, rcTune_.bottom - 6 },
                      C(style_ == 0 ? T.accent : T.accent3, 75));

        // ---- Card header decorations
        if (style_ == 1) {
            dragonScratch(g, static_cast<REAL>(rcTune_.right) - 300.f, static_cast<REAL>(rcTune_.top) + 16.f, 70.f, C(T.accent, 85), 1.5f, false);
            dragonScratch(g, static_cast<REAL>(rcTune_.right) - 190.f, static_cast<REAL>(rcTune_.top) + 16.f, 60.f, C(T.accent, 85), 1.5f, false);
            // Sharp kunai slashes (AKALI)
            penLine(g, static_cast<REAL>(rcTune_.left) + 112.f, static_cast<REAL>(rcTune_.top) + 22.f,
                    static_cast<REAL>(rcTune_.left) + 132.f, static_cast<REAL>(rcTune_.top) + 9.f, C(T.accent3, 150), 1.8f);
            penLine(g, static_cast<REAL>(rcTune_.left) + 120.f, static_cast<REAL>(rcTune_.top) + 23.f,
                    static_cast<REAL>(rcTune_.left) + 136.f, static_cast<REAL>(rcTune_.top) + 12.f, C(T.accent3, 100), 1.2f);
        } else {
            dripV(g, static_cast<REAL>(rcTune_.left) + 160.f, static_cast<REAL>(rcTune_.top), 10.f, 2.6f, C(T.accent, 110));
            dripV(g, static_cast<REAL>(rcTune_.right) - 170.f, static_cast<REAL>(rcTune_.top), 8.f, 2.2f, C(T.accent3, 110));
            bombDoodle(g, static_cast<REAL>(rcTune_.left) + 300.f, static_cast<REAL>(rcTune_.top) + 16.f, 5.f, C(T.accent, 175));
            // Slanted "POW-POW" (JINX) - bottom left of the plate
            {
                const GraphicsState st = g.Save();
                g.TranslateTransform(static_cast<REAL>(rcTune_.left) + 104.f, static_cast<REAL>(rcTune_.bottom) - 22.f);
                g.RotateTransform(-5.f);
                Font* f = getFont(10.f, true);
                if (f) {
                    SolidBrush b(C(T.accent3, 195));
                    g.DrawString(L"POW-POW", -1, f, PointF(0.f, 0.f), &b);
                }
                g.Restore(st);
            }
        }

        txt(g, L"TUNING", RECT{ rcTune_.left + 16, rcTune_.top + 8, rcTune_.left + 110, rcTune_.top + 24 },
            10.f, true, C(T.muted), 0);
        ruleTicks(g, static_cast<REAL>(rcTune_.left) + 70.f, static_cast<REAL>(rcTune_.right) - 116.f,
                  static_cast<REAL>(rcTune_.top) + 16.f, C(T.muted, 120));

        const std::wstring editing = (selProfile_ == 0) ? std::wstring(L"Default")
                                                        : toWide(heroes::nameOf(selProfile_));
        txt(g, L"editing  \u00B7  " + editing,
            RECT{ rcTune_.left + 100, rcTune_.top + 8, rcTune_.right - 16, rcTune_.top + 24 },
            9.5f, false, C(T.textDim, 220), 2, true);

        for (int i = 0; i < 6; ++i) {
            const RECT& row = rcSliderRow_[i];
            const SliderDef& d = kSliders[i];
            const bool hov = (hover_ == H_SL_BASE + i) || (dragSlider_ == i);
            // display-only clamp: the real value may exceed the slider range (e.g. FOV=15 while the range stops at 6)
            const int pos = std::clamp(sliderPosFromCfg(i, c), d.minPos, d.maxPos);

            // --- Name / hint / value
            txt(g, d.name, RECT{ row.left, row.top, row.left + 100, row.top + 22 }, 11.5f, true, C(T.text), 0, true);
            const wchar_t* hintTxt = (i == 4 && c.angleMode) ? L"mouse counts per degree" : d.hint;
            txt(g, hintTxt, RECT{ row.left + 104, row.top, row.right - 92, row.top + 22 }, 10.f, false,
                C(T.muted, 225), 0, true);
            txt(g, sliderValueText(i, c), RECT{ row.right - 92, row.top, row.right, row.top + 22 }, 12.5f, true,
                C(hov ? T.accent : T.text), 2);

            // --- Groove (slider track)
            const int ty = row.top + 30;
            const int th = 8;
            RECT tr{ row.left, ty, row.right, ty + th };
            fillCGV(g, tr, 4.f, C(T.groove), C(T.grooveHi, 170));
            strokeCG(g, tr, 4.f, Color(140, 0, 0, 0), 1.f);

            const float x0 = static_cast<float>(row.left + kThumbPadL);
            const float x1 = static_cast<float>(row.right - kThumbPadR);
            const float t = (d.maxPos > d.minPos)
                                ? static_cast<float>(pos - d.minPos) / static_cast<float>(d.maxPos - d.minPos)
                                : 0.f;
            const float tx = x0 + (x1 - x0) * t;
            if (tx > x0 + 1.f) {
                RECT fr{ row.left, ty, static_cast<int>(std::lroundf(tx)), ty + th };
                if (style_ == 0) fillCGH3(g, fr, 4.f, C(T.accent), C(T.accent2), C(T.accent3));
                else             fillCGH(g, fr, 4.f, C(T.accent), C(T.accent2));
                penLine(g, static_cast<REAL>(fr.left) + 4.f, static_cast<REAL>(ty) + 1.6f,
                        static_cast<REAL>(fr.right) - 3.f, static_cast<REAL>(ty) + 1.6f, Color(70, 255, 255, 255), 1.f);
            }

            // --- Thumb
            const float cy = static_cast<float>(ty) + th * 0.5f;
            if (style_ == 1) {
                drawKunai(g, T, tx, cy, hov);
            } else if (i == 0) {
                if (hov) blob(g, tx, cy, 16.f, C(T.accent3, 130));
                skullIcon(g, tx, cy, 8.f, C(0xFF7CC8), C(0x1A0C1E));
            } else {
                drawBullet(g, T, tx, cy, hov);
            }
        }
    }

    void drawSegmented(Graphics& g, const Theme& T, int cur) {
        txt(g, L"TARGET PRIORITY", RECT{ rcSegCard_.left, rcSegCard_.top - 18, rcSegCard_.left + 160, rcSegCard_.top - 4 },
            9.5f, true, C(T.muted), 0);
        ruleTicks(g, static_cast<REAL>(rcSegCard_.left) + 96.f, static_cast<REAL>(rcSegCard_.right), static_cast<REAL>(rcSegCard_.top) - 11.f,
                  C(T.muted, 110));

        if (style_ == 0) {
            // Slanted "BOOM!" (JINX) - on the right of the header line
            const GraphicsState st = g.Save();
            g.TranslateTransform(static_cast<REAL>(kW - 96), static_cast<REAL>(rcSegCard_.top - 26));
            g.RotateTransform(-7.f);
            {
                Font* f = getFont(13.f, true);
                if (f) {
                    SolidBrush b(C(T.accent3, 200));
                    g.DrawString(L"BOOM!", -1, f, PointF(0.f, 0.f), &b);
                }
            }
            g.Restore(st);
        }

        for (int i = 0; i < 3; ++i) {
            const RECT& r = rcSeg_[i];
            const bool on = (cur == i);
            const bool hov = (hover_ == H_SEG_0 + i);
            if (on) {
                if (style_ == 0) {
                    glowCG(g, r, 8.f, C(T.accent2, 100), 5.f);
                    fillCGH3(g, r, 8.f, C(0x2F9BFF), C(0x7B4DFF), C(0xE0409C));
                    strokeCG(g, r, 8.f, C(T.rimLo, 210), 1.3f);
                    txt(g, kTargetNames[i], r, 11.f, true, Color(255, 255, 255), 1, true);
                } else {
                    glowCG(g, r, 8.f, C(T.accent, 120), 6.f);
                    metal(g, T, r, 8.f, true, 2000);
                    fillCG(g, insetR(r, 2), 7.f, C(T.accent, 36));
                    strokeCG(g, r, 8.f, C(T.accent, 225), 1.5f);
                    txt(g, std::wstring(L"[ ") + kTargetNames[i] + L" ]", r, 11.f, true, C(T.accent), 1, true);
                }
            } else {
                metal(g, T, r, 8.f, hov, 1500);
                if (hov) strokeCG(g, r, 8.f, C(T.accent, 160), 1.2f);
                txt(g, kTargetNames[i], r, 11.f, false, C(hov ? T.text : T.textDim), 1, true);
            }
        }
    }

    void drawSmallButton(Graphics& g, const Theme& T, const RECT& r, int id, const wchar_t* label,
                         bool dangerTint) {
        const bool hov = (hover_ == id) || (pressed_ == id);
        const bool pr = (pressed_ == id);
        const UINT acc = dangerTint ? T.danger : T.accent;
        if (hov && !pr) glowCG(g, r, 9.f, C(acc, 110), 5.f);
        metal(g, T, r, 9.f, hov, 520);
        if (hov) strokeCG(g, r, 9.f, C(acc, pr ? 230 : 180), 1.3f);
        if (pr) fillCG(g, r, 9.f, Color(52, 0, 0, 0));
        txt(g, label, r, 12.f, true, C(T.text), 1, true);
    }

    void drawPopup(Graphics& g, const Theme& T) {
        // Drop shadow
        {
            RECT s1 = rcPopup_;
            OffsetRect(&s1, 0, 8);
            fillCG(g, s1, 14.f, Color(85, 0, 0, 0));
            RECT s2 = rcPopup_;
            OffsetRect(&s2, 0, 3);
            fillCG(g, s2, 13.f, Color(95, 0, 0, 0));
        }
        metal(g, T, rcPopup_, 12.f, true, 1400);
        trimCG(g, rcPopup_, 12.f, C(T.accent, 190), C(T.accent3, 190));
        strokeCG(g, rcPopup_, 12.f, C(T.accent, 170), 1.2f);

        // ---- Search field
        fillCG(g, rcSearch_, 7.f, C(T.groove));
        strokeCG(g, rcSearch_, 7.f, C(T.rimHi, 150), 1.f);
        if (search_.empty()) {
            txt(g, L"Search hero or 0xID\u2026",
                RECT{ rcSearch_.left + 12, rcSearch_.top, rcSearch_.right - 12, rcSearch_.bottom },
                11.f, false, C(T.muted, 205), 0, true);
        } else {
            txt(g, search_, RECT{ rcSearch_.left + 12, rcSearch_.top, rcSearch_.right - 12, rcSearch_.bottom },
                11.5f, false, C(T.text), 0, true);
            if (caretOn_) {
                const float tw = textW(g, search_, 11.5f, false);
                const float cx = static_cast<float>(rcSearch_.left) + 12.f + tw + 2.f;
                Pen pen(C(T.accent), 1.4f);
                g.DrawLine(&pen, cx, static_cast<REAL>(rcSearch_.top) + 9.f, cx, static_cast<REAL>(rcSearch_.bottom) - 9.f);
            }
        }

        // ---- List
        if (filtered_.empty()) {
            txt(g, L"No hero matches", rcList_, 11.f, false, C(T.muted), 1, true);
            return;
        }

        g.SetClip(RectF(static_cast<REAL>(rcList_.left), static_cast<REAL>(rcList_.top),
                        static_cast<REAL>(rcList_.right - rcList_.left),
                        static_cast<REAL>(rcList_.bottom - rcList_.top)));
        for (int row = 0; row < kPopRows; ++row) {
            const int idx = popupScroll_ + row;
            if (idx >= static_cast<int>(filtered_.size())) break;
            RECT r{ rcList_.left, rcList_.top + row * kRowH, rcList_.right, rcList_.top + (row + 1) * kRowH };
            RECT rr = r;
            InflateRect(&rr, -2, -1);
            const uint32_t id = filtered_[static_cast<size_t>(idx)];
            const bool cur = (id == selProfile_);
            const bool act = (idx == hoverRow_) || (idx == popupSel_);

            if (cur) {
                fillCG(g, rr, 6.f, C(T.accent, 42));
                strokeCG(g, rr, 6.f, C(T.accent, 120), 1.f);
            } else if (act) {
                fillCG(g, rr, 6.f, C(T.panelHotTop, 230));
            }

            const std::wstring nm = (id == 0) ? std::wstring(L"Default \u2014 all heroes")
                                              : toWide(heroes::nameOf(id));
            txt(g, nm, RECT{ r.left + 10, r.top, r.right - 72, r.bottom }, 11.5f, cur,
                C(cur ? T.accent : (act ? T.text : T.textDim)), 0, true);
            if (id != 0) {
                wchar_t hx[16];
                swprintf_s(hx, L"0x%04X", id);
                txt(g, hx, RECT{ r.right - 70, r.top, r.right - 10, r.bottom }, 10.f, false, C(T.muted), 2);
            }
        }
        g.ResetClip();

        // ---- Thin scrollbar
        const int n = static_cast<int>(filtered_.size());
        if (n > kPopRows) {
            const float top = static_cast<float>(rcList_.top) + 4.f;
            const float bot = static_cast<float>(rcList_.bottom) - 4.f;
            const float th = bot - top;
            const float thumbH = std::max(26.f, th * static_cast<float>(kPopRows) / static_cast<float>(n));
            const float tt = static_cast<float>(popupScroll_) / static_cast<float>(n - kPopRows);
            const float ty = top + (th - thumbH) * tt;
            RECT sbar{ rcList_.right - 4, static_cast<int>(ty), rcList_.right - 1, static_cast<int>(ty + thumbH) };
            fillCG(g, sbar, 1.5f, C(T.accent, 160));
        }
    }
};

// =============================================================================
//  Gui::Impl - lifecycle and messages
// =============================================================================
int Gui::Impl::run(Runtime* rt, HINSTANCE inst) {
    rt_   = rt;
    inst_ = inst;

    GdiplusStartupInput gsi;
    if (GdiplusStartup(&gdiToken_, &gsi, nullptr) != Ok) {
        gdiToken_ = 0;
        log_::error("GDI+ startup failed");
        return 1;
    }
    initFormats();
    initMarkFont();

    // Profile list: Default + all heroes (same order as the previous version)
    profileIds_.clear();
    profileIds_.push_back(0);
    {
        int n = 0;
        const auto* infos = heroes::all(n);
        for (int i = 0; i < n; ++i) profileIds_.push_back(infos[i].id);
    }

    style_ = (rt && rt->snapshotCfg().guiStyle == 1) ? 1 : 0;

    // ---- DPI: GUI thread only (per-monitor v2) + vector scaling instead of stretching the window
    //  Note: SetProcessDpiAwareness is NOT called - the aim loop and overlay keep the old behaviour.
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    {
        HDC sdc = GetDC(nullptr);
        if (sdc) {
            const int dpi = GetDeviceCaps(sdc, LOGPIXELSX);
            if (dpi >= 72 && dpi <= 480) scale_ = static_cast<float>(dpi) / 96.f;
            ReleaseDC(nullptr, sdc);
        }
        if (scale_ < 1.f) scale_ = 1.f;
        winW_ = static_cast<int>(std::lroundf(static_cast<float>(kW) * scale_));
        winH_ = static_cast<int>(std::lroundf(static_cast<float>(kH) * scale_));
    }

    WNDCLASSEXW wc{};
    wc.cbSize        = sizeof(wc);
    wc.style         = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc   = &Gui::Impl::wndProc;
    wc.hInstance     = inst;
    wc.hCursor       = LoadCursorW(nullptr, kCurArrow);
    wc.hbrBackground = nullptr;
    wc.lpszClassName = L"OW2AimGuiWnd";
    RegisterClassExW(&wc);

    const int sw = GetSystemMetrics(SM_CXSCREEN);
    const int sh = GetSystemMetrics(SM_CYSCREEN);
    int wx = (sw - winW_) / 2;
    int wy = (sh - winH_) / 2;
    if (wy < 24) wy = 24;
    if (wx < 0)  wx = 0;

    hwnd_ = CreateWindowExW(WS_EX_APPWINDOW, L"OW2AimGuiWnd",
                            style_ == 1 ? L"Project OW AIM ASSIST \u2014 AKALI"
                                        : L"Project OW AIM ASSIST \u2014 JINX",
                            WS_POPUP | WS_MINIMIZEBOX | WS_SYSMENU | WS_CLIPCHILDREN,
                            wx, wy, winW_, winH_, nullptr, nullptr, inst, this);
    if (!hwnd_) {
        releaseResources();
        return 1;
    }

    // Win11: rounded window corners + dark system frame (when available)
    {
        const DWORD corner = kDwmCornerRound;
        DwmSetWindowAttribute(hwnd_, kDwmwaCornerPref, &corner, sizeof(corner));
        const BOOL dark = TRUE;
        DwmSetWindowAttribute(hwnd_, kDwmwaDarkMode, &dark, sizeof(dark));
    }

    if (rt) rt->guiTid.store(GetCurrentThreadId());

    ShowWindow(hwnd_, SW_SHOW);
    UpdateWindow(hwnd_);

    SetTimer(hwnd_, 1, 200, nullptr);
    // Insert = show/hide the GUI window (global hotkey - works while playing)
    if (!RegisterHotKey(hwnd_, 1, 0, VK_INSERT))
        log_::info("RegisterHotKey(INSERT) failed (maybe taken by another app)");

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    UnregisterHotKey(hwnd_, 1);
    KillTimer(hwnd_, 1);

    releaseResources();
    if (gdiToken_) { GdiplusShutdown(gdiToken_); gdiToken_ = 0; }
    return 0;
}

LRESULT CALLBACK Gui::Impl::wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        auto* self = static_cast<Impl*>(cs->lpCreateParams);
        self->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        return TRUE;
    }
    auto* self = reinterpret_cast<Impl*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (!self) return DefWindowProcW(hwnd, msg, wp, lp);
    return self->handle(msg, wp, lp);
}

LRESULT Gui::Impl::handle(UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE:
        layout();
        lastSig_ = statusSignature();
        return 0;

    case WM_NCHITTEST: {
        // Integrated title bar = native drag area (HTCAPTION) except for the buttons
        POINT pt{ static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)) };
        ScreenToClient(hwnd_, &pt);
        pt.x = toLogical(pt.x);
        pt.y = toLogical(pt.y);
        if (pt.y < kTitleH && hitTest(pt.x, pt.y) == H_NONE) return HTCAPTION;
        return HTCLIENT;
    }

    case WM_ERASEBKGND:
        return 1;

    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC hdc = BeginPaint(hwnd_, &ps);
        paint(hdc);
        EndPaint(hwnd_, &ps);
        return 0;
    }

    case WM_SETCURSOR: {
        if (LOWORD(lp) == HTCLIENT) {
            POINT pt{};
            GetCursorPos(&pt);
            ScreenToClient(hwnd_, &pt);
            pt.x = toLogical(pt.x);
            pt.y = toLogical(pt.y);
            const int h = hitTest(pt.x, pt.y);
            LPCWSTR cur = kCurArrow;
            if (h > H_NONE && h < H_SL_BASE) {
                cur = kCurHand;
                if (h == H_POPUP) {
                    const POINT p2{ pt.x, pt.y };
                    cur = kCurArrow;
                    if (PtInRect(&rcSearch_, p2)) cur = kCurIBeam;
                    else if (PtInRect(&rcList_, p2)) cur = kCurHand;
                }
            }
            SetCursor(LoadCursorW(nullptr, cur));
            return TRUE;
        }
        break;
    }

    case WM_MOUSEMOVE:
        onMouseMove(toLogical(static_cast<short>(LOWORD(lp))), toLogical(static_cast<short>(HIWORD(lp))));
        return 0;

    case WM_MOUSELEAVE:
        trackingLeave_ = false;
        if (hover_ != H_NONE || hoverRow_ != -1) {
            hover_ = H_NONE;
            hoverRow_ = -1;
            InvalidateRect(hwnd_, nullptr, FALSE);
        }
        return 0;

    case WM_LBUTTONDOWN:
        onLButtonDown(toLogical(static_cast<short>(LOWORD(lp))), toLogical(static_cast<short>(HIWORD(lp))));
        return 0;

    case WM_LBUTTONUP:
        onLButtonUp(toLogical(static_cast<short>(LOWORD(lp))), toLogical(static_cast<short>(HIWORD(lp))));
        return 0;

    case WM_CAPTURECHANGED:
        // Lost the mouse capture while dragging a slider (Alt+Tab etc.) - end the drag so it does not stick
        if (dragSlider_ >= 0) {
            dragSlider_ = -1;
            InvalidateRect(hwnd_, nullptr, FALSE);
        }
        return 0;

    case WM_MOUSEWHEEL: {
        POINT pt{ static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)) };
        ScreenToClient(hwnd_, &pt);
        onWheel(static_cast<short>(HIWORD(wp)), toLogical(pt.x), toLogical(pt.y));
        return 0;
    }

    case WM_CHAR:
        onChar(static_cast<wchar_t>(wp));
        return 0;

    case WM_KEYDOWN:
        if (popupOpen_) {
            switch (wp) {
            case VK_ESCAPE: closePopup(); return 0;
            case VK_RETURN:
                if (popupSel_ >= 0 && popupSel_ < static_cast<int>(filtered_.size()))
                    pickProfile(filtered_[static_cast<size_t>(popupSel_)]);
                return 0;
            case VK_UP:   moveSel(-1); return 0;
            case VK_DOWN: moveSel(1);  return 0;
            case VK_HOME: popupSel_ = 0; popupScroll_ = 0; InvalidateRect(hwnd_, nullptr, FALSE); return 0;
            case VK_END:
                popupSel_ = static_cast<int>(filtered_.size()) - 1;
                popupScroll_ = std::max(0, popupSel_ - kPopRows + 1);
                InvalidateRect(hwnd_, nullptr, FALSE);
                return 0;
            default: break;
            }
        }
        return 0;

    case WM_HOTKEY:
        if (wp == 1) {   // INSERT
            if (IsWindowVisible(hwnd_)) {
                ShowWindow(hwnd_, SW_HIDE);
            } else {
                ShowWindow(hwnd_, SW_SHOW);
                SetWindowPos(hwnd_, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
                SetForegroundWindow(hwnd_);
                InvalidateRect(hwnd_, nullptr, TRUE);
            }
        }
        return 0;

    case WM_ACTIVATE:
        if (LOWORD(wp) == WA_INACTIVE && popupOpen_) closePopup();
        return 0;

    case WM_TIMER:
        onTimer();
        return 0;

    case WM_CLOSE:
        if (rt_) rt_->stop.store(true);
        DestroyWindow(hwnd_);
        return 0;

    case WM_DESTROY:
        if (savePending_) doSave();
        releaseResources();
        PostQuitMessage(0);
        return 0;

    default:
        break;
    }
    return DefWindowProcW(hwnd_, msg, wp, lp);
}

// =============================================================================
//  Gui - public facade (PIMPL)
// =============================================================================
Gui::Gui() : d_(new Impl()) {}

Gui::~Gui() {
    delete d_;
    d_ = nullptr;
}

int Gui::run(Runtime* rt, HINSTANCE inst) {
    return d_->run(rt, inst);
}

void Gui::hideConsole() {
    if (HWND c = GetConsoleWindow()) ShowWindow(c, SW_HIDE);
}
