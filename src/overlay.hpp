#pragma once
#include <atomic>
#include <mutex>
#include <thread>

#include "aim_math.hpp"

// -----------------------------------------------------------------------------
//  Overlay - transparent click-through window that draws the FOV circle on top.
//
//  Technique: Win32 Layered Window + GDI (no extra drawing libraries).
//  WS_EX_LAYERED + LWA_COLORKEY (black) = transparent background.
//  WS_EX_TRANSPARENT = mouse clicks pass through the game.
//  WS_EX_TOOLWINDOW  = hidden from Alt-Tab.
//
//  Note: the overlay is always on top of the game - disable it if needed
//  (overlay = 0 in config.ini or -DOW2_ENABLE_OVERLAY=OFF).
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
