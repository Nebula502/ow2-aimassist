// =============================================================================
//  main.cpp - OW2 (Battle.net) external aim assist - entry point
// =============================================================================
//  Threads:
//    * main thread   : control window (Win32 GUI) or console mode (--nogui)
//    * aim thread    : aim loop (read + compute + input)
//    * overlay thread: transparent window above the game (optional)
//
//  Default mode: opens the control window (Gui) and hides the console.
//  Options: --nogui (no window) | --showconsole (keep the console) |
//           --debug (verbose) | --config <path> | --arduino COM3 (if built with Arduino)
// =============================================================================

#include "aim_loop.hpp"
#include "config.hpp"
#include "gui.hpp"
#include "input.hpp"
#include "logger.hpp"
#include "runtime.hpp"
#include "verifier.hpp"
#include "watchdog.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>

#include <memory>
#include <string>
#include <thread>

#pragma comment(lib, "winmm.lib")

namespace {

Runtime* g_rt = nullptr;

BOOL WINAPI consoleHandler(DWORD signal) {
    if (signal == CTRL_C_EVENT || signal == CTRL_BREAK_EVENT || signal == CTRL_CLOSE_EVENT) {
        if (g_rt) g_rt->stop.store(true);
        return TRUE;
    }
    return FALSE;
}

std::string wideToUtf8(const wchar_t* w) {
    if (!w) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string out(static_cast<size_t>(n - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w, -1, out.data(), n, nullptr, nullptr);
    return out;
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCtrlHandler(consoleHandler, TRUE);

    // Offsets tool commands (CLI only, no GUI): --verify / --find-offsets / --scan-capacity /
    // --calibrate / --dump-heroes / --snapshot / --diff / --gen-signatures
    // (returns -1 when none of these commands was given -> continue in normal mode)
    {
        const int rc = runOffsetsCli(argc, argv);
        if (rc >= 0) return rc;
    }

    std::string configPath = "config.ini";
    bool forceVerbose = false;
    bool noGui        = false;
    bool showConsole  = false;
    std::string arduinoPort;

    for (int i = 1; i < argc; ++i) {
        const std::wstring a = argv[i];
        if (a == L"--config" && i + 1 < argc)        configPath = wideToUtf8(argv[++i]);
        else if (a == L"--debug")                    forceVerbose = true;
        else if (a == L"--nogui")                    noGui = true;
        else if (a == L"--showconsole")              showConsole = true;
        else if (a == L"--arduino" && i + 1 < argc)  arduinoPort = wideToUtf8(argv[++i]);
    }

    Config cfg;
    const bool cfgLoaded = cfg.load(configPath);
    if (forceVerbose) cfg.verbose = true;

    log_::init("aimassist.log", cfg.verbose);
    if (!cfgLoaded) {
        log_::error("could not load config '%s' - using built-in defaults", configPath.c_str());
    }

    // Privilege check: must run as Administrator, otherwise GetAsyncKeyState and SendInput are
    // blocked while the game (Elevated) is in the foreground
    {
        HANDLE tok = nullptr;
        if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &tok)) {
            TOKEN_ELEVATION el{};
            DWORD sz = sizeof(el);
            if (GetTokenInformation(tok, TokenElevation, &el, sizeof(el), &sz)) {
                if (el.TokenIsElevated)
                    log_::info("elevated: YES");
                else
                    log_::error("NOT ELEVATED - run as Administrator, otherwise hotkeys/SendInput are blocked while the game has focus");
            }
            CloseHandle(tok);
        }
    }

    Runtime rt;
    rt.configPath = configPath;
    rt.setCfg(cfg);
    rt.setBaseCfg(cfg);
    {
        const size_t slash = configPath.find_last_of("\\/");
        rt.profilesPath = (slash == std::string::npos) ? "profiles.ini"
                                                       : configPath.substr(0, slash + 1) + "profiles.ini";
        if (rt.profiles.load(rt.profilesPath))
            log_::info("profiles loaded: %zu hero profiles (%s)", rt.profiles.heroes.size(), rt.profilesPath.c_str());
    }
    rt.overlayVisible.store(cfg.overlay);
    rt.setMessage("starting...");
    g_rt = &rt;

    timeBeginPeriod(1); // 1 ms timer resolution

    // ---- input backend ----
    std::unique_ptr<InputBackend> input;
#ifdef OW2_ENABLE_ARDUINO
    if (!arduinoPort.empty()) {
        auto a = std::make_unique<ArduinoBackend>();
        if (a->open(arduinoPort, 115200)) {
            input = std::move(a);
            log_::info("input backend: ArduinoHID on %s", arduinoPort.c_str());
        } else {
            log_::error("Arduino open failed on %s - falling back to SendInput", arduinoPort.c_str());
        }
    }
#else
    if (!arduinoPort.empty()) {
        log_::error("built without OW2_ENABLE_ARDUINO - ignoring --arduino");
    }
#endif
    if (!input) {
        input = std::make_unique<SendInputBackend>();
        log_::info("input backend: SendInput");
    }

    // ---- aim loop thread ----
    std::thread aimThread([&rt, in = std::move(input)]() mutable {
        runAimLoop(rt, std::move(in));
    });

    // ---- watchdog thread (writes stacks if the GUI / aim thread stalls) ----
    std::thread wdThread([&rt]() { watchdogMain(&rt); });

    // ---- main thread: GUI or console ----
    if (noGui) {
        log_::info("running without GUI (--nogui). Ctrl+C to stop.");
        while (!rt.stop.load()) {
            Sleep(50);
        }
    } else {
        if (!showConsole) { FreeConsole(); }  // remove the console completely in GUI mode (no console window = no hang)
        Gui gui;
        gui.run(&rt, GetModuleHandleW(nullptr));
        rt.stop.store(true);
    }

    if (aimThread.joinable()) aimThread.join();
    if (wdThread.joinable())  wdThread.join();
    g_rt = nullptr;

    timeEndPeriod(1);
    log_::info("shutdown");
    log_::shutdown();
    return 0;
}
