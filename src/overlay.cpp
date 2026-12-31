#include "overlay.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <chrono>

namespace {

const wchar_t* kOverlayClass = L"OW2AimOverlayWnd";

LRESULT CALLBACK overlayProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);

        RECT rc{};
        GetClientRect(hwnd, &rc);

        HBRUSH black = CreateSolidBrush(RGB(0, 0, 0));
        FillRect(hdc, &rc, black);
        DeleteObject(black);

        OverlayState* st = reinterpret_cast<OverlayState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (st) {
            OverlayFrame f{};
            {
                std::lock_guard<std::mutex> lk(st->mtx);
                f = st->frame;
            }

            if (f.enabled) {
                SetBkMode(hdc, TRANSPARENT);

                // دائرة FOV
                const int r = static_cast<int>(f.fovRadiusPx);
                if (r > 1) {
                    HPEN pen = CreatePen(PS_SOLID, 2, RGB(255, 70, 70));
                    HGDIOBJ oldPen = SelectObject(hdc, pen);
                    HGDIOBJ oldBrush = SelectObject(hdc, GetStockObject(NULL_BRUSH));
                    Ellipse(hdc,
                            static_cast<int>(f.center.x) - r, static_cast<int>(f.center.y) - r,
                            static_cast<int>(f.center.x) + r, static_cast<int>(f.center.y) + r);
                    SelectObject(hdc, oldBrush);
                    SelectObject(hdc, oldPen);
                    DeleteObject(pen);
                }

                // خط من المركز إلى الهدف
                if (f.hasTarget) {
                    HPEN linePen = CreatePen(PS_SOLID, 1, RGB(0, 255, 90));
                    HGDIOBJ oldPen = SelectObject(hdc, linePen);
                    MoveToEx(hdc, static_cast<int>(f.center.x), static_cast<int>(f.center.y), nullptr);
                    LineTo(hdc, static_cast<int>(f.targetScreen.x), static_cast<int>(f.targetScreen.y));
                    SelectObject(hdc, oldPen);
                    DeleteObject(linePen);

                    // مربع حول الهدف
                    HPEN boxPen = CreatePen(PS_SOLID, 1, RGB(0, 255, 90));
                    HGDIOBJ oldPen2 = SelectObject(hdc, boxPen);
                    HGDIOBJ oldBrush2 = SelectObject(hdc, GetStockObject(NULL_BRUSH));
                    Rectangle(hdc,
                              static_cast<int>(f.targetScreen.x) - 8, static_cast<int>(f.targetScreen.y) - 8,
                              static_cast<int>(f.targetScreen.x) + 8, static_cast<int>(f.targetScreen.y) + 8);
                    SelectObject(hdc, oldBrush2);
                    SelectObject(hdc, oldPen2);
                    DeleteObject(boxPen);
                }
            }
        }

        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_DISPLAYCHANGE: {
        // تغيّرت دقة/طور العرض (مثلاً خروج اللعبة من Fullscreen) — نعيد ضبط حجم النافذة للشاشة الحالية
        const int sx = GetSystemMetrics(SM_XVIRTUALSCREEN);
        const int sy = GetSystemMetrics(SM_YVIRTUALSCREEN);
        const int sw = GetSystemMetrics(SM_CXVIRTUALSCREEN);
        const int sh = GetSystemMetrics(SM_CYVIRTUALSCREEN);
        SetWindowPos(hwnd, HWND_TOPMOST, sx, sy, sw, sh, SWP_NOACTIVATE);
        return 0;
    }
    case WM_DESTROY:
        return 0;
    default:
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
}

} // namespace

Overlay::~Overlay() {
    stop();
}

bool Overlay::start(OverlayState* state) {
    if (running_.load()) return true;
    state_ = state;
    running_.store(true);
    thread_ = std::thread([this]() { loop(); });
    return true;
}

void Overlay::stop() {
    if (!running_.load()) {
        if (thread_.joinable()) thread_.join();
        return;
    }
    running_.store(false);
    if (thread_.joinable()) thread_.join();
}

void Overlay::loop() {
    WNDCLASSEXW wc{};
    wc.cbSize        = sizeof(wc);
    wc.lpfnWndProc   = overlayProc;
    wc.hInstance     = GetModuleHandleW(nullptr);
    wc.lpszClassName = kOverlayClass;
    wc.hCursor       = LoadCursor(nullptr, IDC_ARROW);
    RegisterClassExW(&wc);

    const int sx = GetSystemMetrics(SM_XVIRTUALSCREEN);
    const int sy = GetSystemMetrics(SM_YVIRTUALSCREEN);
    const int sw = GetSystemMetrics(SM_CXVIRTUALSCREEN);
    const int sh = GetSystemMetrics(SM_CYVIRTUALSCREEN);

    HWND hwnd = CreateWindowExW(
        WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        kOverlayClass, L"", WS_POPUP,
        sx, sy, sw, sh,
        nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);

    if (!hwnd) {
        running_.store(false);
        UnregisterClassW(kOverlayClass, GetModuleHandleW(nullptr));
        return;
    }

    SetLayeredWindowAttributes(hwnd, RGB(0, 0, 0), 0, LWA_COLORKEY);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(state_));
    ShowWindow(hwnd, SW_SHOWNOACTIVATE);
    hwnd_ = reinterpret_cast<unsigned long long>(hwnd);

    bool lastEnabled = false;
    while (running_.load()) {
        // مهم جداً: لازم الخيط يفرّغ طابور رسائله (PeekMessage/DispatchMessage).
        // بدونه أي رسالة للنافذة (WM_DISPLAYCHANGE / WM_ACTIVATEAPP / WM_PAINT ...)
        // — وأهمها عند تغيير الفوكس أو طور العرض (Fullscreen ↔ Desktop) — ما تُعالَج،
        // فـ Windows يعتبر النافذة "Not Responding" ويطلع "ow2_aimassist.exe is not responding"
        // ويقفل البرنامج كله بعد 5 ثواني. هذا كان سبب التعليق المتكرر.
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) { running_.store(false); break; }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (!running_.load()) break;

        bool en = false;
        if (state_) {
            std::lock_guard<std::mutex> lk(state_->mtx);
            en = state_->frame.enabled;
        }
        if (en || lastEnabled) {
            InvalidateRect(hwnd, nullptr, TRUE);
            UpdateWindow(hwnd);
            lastEnabled = en;
            std::this_thread::sleep_for(std::chrono::milliseconds(16));
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(30));
        }
    }

    DestroyWindow(hwnd);
    hwnd_ = 0;
    UnregisterClassW(kOverlayClass, GetModuleHandleW(nullptr));
}
