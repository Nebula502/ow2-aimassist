#pragma once
#include <atomic>
#include <mutex>
#include <thread>

#include "aim_math.hpp"

// -----------------------------------------------------------------------------
//  Overlay — نافذة شفافة click-through تعرض دائرة الـ FOV وخط نحو الهدف.
//
//  التقنية: Win32 Layered Window + GDI (بدون أي مكتبات خارجية).
//  WS_EX_LAYERED + LWA_COLORKEY(أسود) = الشفافية.
//  WS_EX_TRANSPARENT = النقرات تمرّ للعبة.
//  WS_EX_TOOLWINDOW  = لا تظهر في Alt-Tab.
//
//  ملاحظة: هذه نافذة منفصلة فوق اللعبة — أي overlay خارجي بهذه الطريقة
//  قابل للملاحظة نظرياً من قِبل أي نظام مراقبة نوافذ. يمكن تعطيله كلياً
//  عبر overlay = 0 في config.ini أو -DOW2_ENABLE_OVERLAY=OFF.
// -----------------------------------------------------------------------------
struct OverlayFrame {
    bool  enabled     = false;
    float fovRadiusPx = 0.f;
    Vec2  center{};
    bool  hasTarget   = false;
    Vec2  targetScreen{};
};

struct OverlayState {
    std::mutex   mtx;
    OverlayFrame frame;
};

class Overlay {
public:
    ~Overlay();

    bool start(OverlayState* state);
    void stop();
    bool running() const { return running_.load(); }

private:
    void loop();

    OverlayState*     state_ = nullptr;
    std::atomic<bool> running_{ false };
    std::thread       thread_;
    unsigned long long hwnd_ = 0;
};
