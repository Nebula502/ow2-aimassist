#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include "runtime.hpp"

// -----------------------------------------------------------------------------
//  Gui - control window for Project OW AIM ASSIST (v3.2 "Metal / Graffiti")
//
//  Fully custom-drawn interface on GDI+:
//    * frameless window (WS_POPUP) + integrated title bar (drag / minimize / close)
//    * two themes: JINX (electric cyan/violet/magenta) and AKALI (dark emerald/crimson)
//    * every element is rounded/chamfered: cards, buttons, switches, sliders, lists
//    * full states for every control: normal / hover / pressed / disabled + search focus
//    * same features as before, no changes to the aim logic:
//        - AIM ON/OFF (F8) - EXIT (F7) - FOV circle (F6) - Angle mode - Wall check
//        - 6 sliders (FOV / Smoothing / Max step / Jitter / Mouse scale / Poll rate)
//        - TARGET PRIORITY (3 modes) - PROFILE per hero + search + auto tracking
//        - Save now - Reload (F9) - Reset profile - auto-save - INSERT show/hide
//
//  The implementation is fully hidden in gui.cpp (PIMPL) so no GDI+ headers leak out.
// -----------------------------------------------------------------------------
class Gui {
public:
    Gui();
    ~Gui();
    Gui(const Gui&) = delete;
    Gui& operator=(const Gui&) = delete;

    // Runs until the window is closed (or rt->stop becomes true from another thread).
    int run(Runtime* rt, HINSTANCE inst);

    static void hideConsole();

private:
    struct Impl;
    Impl* d_;
};
