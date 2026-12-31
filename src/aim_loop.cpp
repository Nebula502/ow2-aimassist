// =============================================================================
//  aim_loop.cpp - aim loop: Overwatch 2 build 2.26.0.1.156318
//  Path: ENTITY_LIST -> entities -> decrypt components (Health/Team/Link/Transform)
//        + encrypted ViewMatrix -> target pick -> aim (SendInput)
// =============================================================================

#include "aim_loop.hpp"

#include "aim_math.hpp"
#include "frame.hpp"
#include "heroes.hpp"
#include "humanizer.hpp"
#include "logger.hpp"
#include "offsets.hpp"
#include "overlay.hpp"
#include "process.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

namespace {

inline bool keyDown(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }

inline int roundToInt(float v) { return static_cast<int>(v >= 0.f ? v + 0.5f : v - 0.5f); }

} // namespace

int runAimLoop(Runtime& rt, std::unique_ptr<InputBackend> input) {
    using namespace std::chrono;

    rt.setMessage("looking for Overwatch.exe ...");

    Process proc;
    while (!rt.stop.load()) {
        std::string err;
        if (proc.attach(L"Overwatch.exe", &err)) break;
        rt.setMessage("looking for Overwatch.exe ... (" + err + ")");
        for (int i = 0; i < 20 && !rt.stop.load(); ++i) std::this_thread::sleep_for(milliseconds(50));
    }
    if (rt.stop.load()) return 0;

    const auto baseOpt = proc.moduleBase(L"Overwatch.exe");
    if (!baseOpt) { rt.setMessage("moduleBase failed"); rt.stop.store(true); return 1; }
    const uintptr_t base = *baseOpt;
    log_::info("attached pid=%lu base=0x%llX", static_cast<unsigned long>(proc.pid()),
               static_cast<unsigned long long>(base));

    // component decryption keys
    CompKeys keys;
    readCompKeys(proc, base, keys);
    if (!keys.key) { rt.setMessage("component key read failed"); rt.stop.store(true); return 2; }
    log_::info("comp keys: key=0x%llX bkey=0x%X", static_cast<unsigned long long>(keys.key), static_cast<unsigned>(keys.bkey));

    OverlayState overlayState;
    Overlay overlay;
    bool overlayStarted = false;

    Humanizer humanizer(static_cast<uint32_t>(GetTickCount64() & 0xFFFFFFFFull));

    const int screenW = GetSystemMetrics(SM_CXSCREEN);
    const int screenH = GetSystemMetrics(SM_CYSCREEN);
    const Vec2 center{ screenW * 0.5f, screenH * 0.5f };

    Status st;
    st.attached = true;
    st.offsetsOk = true;
    rt.setStatus(st);

    bool togglePrev = false, reloadPrev = false, overlayPrev = false;
    auto lastReload = steady_clock::now();
    auto lastDebug  = steady_clock::now();
    auto lastStatus = steady_clock::now();
    auto fpsStart   = steady_clock::now();
    int   frameCount = 0;
    float fps = 0.f;

    rt.loopTid.store(GetCurrentThreadId());
    while (!rt.stop.load()) {
        rt.loopTick.fetch_add(1);
        const auto t0 = steady_clock::now();
        const Config cfg = rt.snapshotCfg();

        if (keyDown(cfg.panicKey)) { rt.stop.store(true); break; }

        const bool tk = keyDown(cfg.toggleKey);
        if (tk && !togglePrev) { rt.aimEnabled.store(!rt.aimEnabled.load()); log_::info("aim %s", rt.aimEnabled.load() ? "ON" : "OFF"); }
        togglePrev = tk;

        const bool rk = keyDown(cfg.reloadKey);
        if (rk && !reloadPrev && duration_cast<milliseconds>(t0 - lastReload).count() > 500) {
            Config fresh;
            if (fresh.load(rt.configPath)) { rt.setCfg(fresh); log_::info("config reloaded"); }
            lastReload = t0;
        }
        reloadPrev = rk;

        // show/hide the FOV circle key (default F6) - works even when aim is OFF
        const bool ovk = keyDown(cfg.overlayKey);
        if (ovk && !overlayPrev) {
            const bool nowVis = !rt.overlayVisible.load();
            rt.overlayVisible.store(nowVis);
            log_::info("overlay circle %s", nowVis ? "ON" : "OFF");
        }
        overlayPrev = ovk;

#ifndef OW2_DISABLE_OVERLAY
        if (cfg.overlay && !overlayStarted) { overlay.start(&overlayState); overlayStarted = true; }
#endif

        if (!rt.aimEnabled.load()) {
            if (overlayStarted) { std::lock_guard<std::mutex> lk(overlayState.mtx); overlayState.frame.enabled = false; }
            ++frameCount;
            std::this_thread::sleep_for(milliseconds(4));
            continue;
        }

        // ---- frame read (same shared function as verifier) ----
        FrameData fr;
        if (!readFrameOnce(proc, base, keys, fr, screenW, screenH) || !fr.viewOk) {
            ++frameCount; std::this_thread::sleep_for(milliseconds(4)); continue;
        }
        const Mat4& view = fr.view;
        const Mat4& vp   = fr.vp;
        const Vec3 camWorld = fr.cam;
        const Vec3 camRow   = fr.cam;
        const uint32_t localUid = fr.localUid;
        Ent* local = (fr.localIdx >= 0) ? &fr.ents[static_cast<size_t>(fr.localIdx)] : nullptr;
        const uint32_t curHero = fr.heroId;
        const std::vector<Ent>& ents = fr.ents;
        std::vector<Ent>& entsMut = fr.ents;

        // ---- hero lock + apply its profile (must stay: the block was removed by a refactor before) ----
        {
            static uint32_t candHero = 0;
            static steady_clock::time_point candSince{};
            if (curHero != candHero) { candHero = curHero; candSince = steady_clock::now(); }
            if (candHero != 0 && candHero != rt.heroId.load() &&
                duration_cast<milliseconds>(steady_clock::now() - candSince).count() >= 1200) {
                rt.heroId.store(candHero);
                const bool hasProf = rt.refreshEffective();
                log_::info("hero: %s (0x%04X) -> %s profile", heroes::nameOf(candHero).c_str(), candHero,
                           hasProf ? "hero" : "default");
            }
        }

        const float fovRadiusPx =
            (screenH * 0.5f) *
            std::tan(cfg.fovDegrees * math::kDeg2Rad) /
            std::tan(cfg.gameFovDegrees * 0.5f * math::kDeg2Rad);

        // ---- wall check (is the target behind a wall?) - via GetPixel on the body-mid screen point ----
        //  * only runs when the game is in the foreground (fullscreen): the image covers the whole screen.
        //  * probe point = rayProbe (half the head height). If it is a flat color (wall/ground)
        //    we mark it occluded and skip the target (visibility = 1).
        //  * if the game is not in front or the read fails -> everyone counts as visible (safe fallback).
        if (cfg.visibility != 0) {
            bool fgOk = false;
            HWND fg = GetForegroundWindow();
            if (fg) {
                DWORD fgPid = 0;
                GetWindowThreadProcessId(fg, &fgPid);
                fgOk = (fgPid == proc.pid());
            }
            HDC sdc = fgOk ? GetDC(nullptr) : nullptr;
            if (sdc) {
                for (auto& e : entsMut) {
                    if (e.addr == (local ? local->addr : 0)) continue;
                    if (!e.alive || !e.screenRayValid) continue;
                    if (e.team != 0 && local && local->team != 0 && e.team == local->team) continue;
                    if (e.dist <= 0.f || e.dist > cfg.maxAimDistance) continue;
                    const float d2 = math::dist2(e.screenRay, center);
                    if (d2 > fovRadiusPx) continue;
                    const int px = static_cast<int>(std::lround(e.screenRay.x));
                    const int py = static_cast<int>(std::lround(e.screenRay.y));
                    if (px < 5 || py < 1 || px >= screenW - 5 || py >= screenH - 1) continue;
                    // 3 horizontal samples (left/center/right): a real target forms an edge (contrast) with its surroundings.
                    //  Measured note: a target at dH=14.85m is ~14px wide (7px tall) on screen, so a 4px
                    //  horizontal gap sits inside the body and gives a false "flat" - therefore also sample
                    //  vertically (+-10px) and only mark occluded when BOTH directions are flat.
                    const COLORREF c0 = GetPixel(sdc, px - 4, py);
                    const COLORREF c1 = GetPixel(sdc, px,     py);
                    const COLORREF c2 = GetPixel(sdc, px + 4, py);
                    const int dsumH =
                        std::abs(static_cast<int>(GetRValue(c0)) - static_cast<int>(GetRValue(c2))) +
                        std::abs(static_cast<int>(GetGValue(c0)) - static_cast<int>(GetGValue(c2))) +
                        std::abs(static_cast<int>(GetBValue(c0)) - static_cast<int>(GetBValue(c2)));
                    const int pyA = py - 10, pyB = py + 10;
                    const COLORREF v0 = (pyA >= 0) ? GetPixel(sdc, px, pyA) : c1;
                    const COLORREF v1 = (pyB < screenH) ? GetPixel(sdc, px, pyB) : c1;
                    const int dsumV =
                        std::abs(static_cast<int>(GetRValue(v0)) - static_cast<int>(GetRValue(v1))) +
                        std::abs(static_cast<int>(GetGValue(v0)) - static_cast<int>(GetGValue(v1))) +
                        std::abs(static_cast<int>(GetBValue(v0)) - static_cast<int>(GetBValue(v1)));
                    const int lum = static_cast<int>(GetRValue(c1)) + GetGValue(c1) + GetBValue(c1);
                    // wall/ground: flat horizontally and vertically (both < 9) and not sky brightness -> occluded
                    const bool flatH   = (dsumH < 9);
                    const bool flatV   = (dsumV < 9);
                    const bool notSky  = (lum > 60 && lum < 520);
                    if (flatH && flatV && notSky) e.occluded = true;
                }
                ReleaseDC(nullptr, sdc);
            }
        }

        // ---- pick target ----
        const bool aimKeyHeld = keyDown(cfg.aimKey);
        bool found = false;
        Ent best{};
        float bestMetric = 1e9f;

        if (aimKeyHeld && local) {
            for (const auto& e : ents) {
                if (e.addr == local->addr) continue;
                if (!e.alive) continue;
                if (e.team != 0 && local->team != 0 && e.team == local->team) continue;
                if (!e.screenValid) continue;
                if (e.dist <= 0.f || e.dist > cfg.maxAimDistance) continue;
                if (cfg.visibility != 0 && e.occluded) continue;   // behind a wall -> ignore

                const float d2 = math::dist2(e.screen, center);
                if (d2 > fovRadiusPx) continue;

                float metric = d2;
                if (cfg.targetMode == 1) metric = e.dist;
                else if (cfg.targetMode == 2) metric = e.hp;

                if (metric < bestMetric) { bestMetric = metric; best = e; found = true; }
            }
        }

        { static bool prevFound = false; if (found != prevFound) { prevFound = found; log_::info("target %s", found ? "LOCKED" : "lost"); } }
        // ---- apply aim (pixel delta OR angle delta + humanized micro-steps) ----
        if (found) {
            const float dx = best.screen.x - center.x;
            const float dy = best.screen.y - center.y;

            const float frac = humanizer.stepFraction(cfg.smoothFactor);
            float mvx = 0.f, mvy = 0.f;
            if (cfg.angleMode) {
                // Angle mode: convert the pixel delta to an angle (degrees) via the focal length, then to mouse counts
                const float focal = (fr.focalPx > 1.f)
                                        ? fr.focalPx
                                        : (screenH * 0.5f) / std::tan(cfg.gameFovDegrees * 0.5f * math::kDeg2Rad);
                const float yawDeg   = std::atan2(dx, focal) * math::kRad2Deg;
                const float pitchDeg = std::atan2(dy, focal) * math::kRad2Deg;
                mvx = yawDeg   * frac * cfg.angleScale;
                mvy = pitchDeg * frac * cfg.angleScale;
                if (cfg.aimNoiseDeg > 0.f) {
                    const float noise = humanizer.angleNoise(cfg.aimNoiseDeg);
                    mvx += noise * cfg.angleScale;
                }
            } else {
                mvx = dx * frac * cfg.pixelToMouseScale;
                mvy = dy * frac * cfg.pixelToMouseScale;
                if (cfg.aimNoiseDeg > 0.f) {
                    const float noise = humanizer.angleNoise(cfg.aimNoiseDeg);
                    mvx += noise * cfg.pixelToMouseScale;
                }
            }

            const float mag = std::sqrt(mvx * mvx + mvy * mvy);
            if (mag > cfg.maxStepPixels) {
                const float k = cfg.maxStepPixels / mag;
                mvx *= k; mvy *= k;
            }

            const int outX = roundToInt(mvx) + humanizer.jitterPixels(cfg.jitterSigma);
            const int outY = roundToInt(mvy) + humanizer.jitterPixels(cfg.jitterSigma);
            if (cfg.verbose && cfg.angleMode)
                log_::debug("angle aim: dx=%.1f dy=%.1f focal=%.0fpx -> counts=(%d,%d)", dx, dy, fr.focalPx, outX, outY);
            if (outX != 0 || outY != 0) input->moveRelative(outX, outY);
        }

        // ---- overlay ----
        if (overlayStarted) {
            std::lock_guard<std::mutex> lk(overlayState.mtx);
            OverlayFrame& f = overlayState.frame;
            f.enabled = cfg.overlay && rt.overlayVisible.load();
            f.center = center;
            f.fovRadiusPx = fovRadiusPx;
            f.hasTarget = found;
            if (found) f.targetScreen = best.screen;
        }

        // ---- live snapshot for the GUI radar (read-only copy, does not touch aim logic) ----
        {
            static auto lastSnap = steady_clock::now();
            if (duration_cast<milliseconds>(steady_clock::now() - lastSnap).count() >= 100) {
                FrameSnapshot fs;
                fs.valid = true;
                fs.entities = static_cast<int>(ents.size());
                fs.loopHz = fps;
                fs.fovRadiusPx = fovRadiusPx;
                fs.centerX = center.x; fs.centerY = center.y;
                fs.targetDist = found ? best.dist : 0.f;
                fs.targetHp = found ? static_cast<int>(best.hp) : 0;
                fs.stamp = GetTickCount64();
                fs.dots.reserve(ents.size());
                for (const auto& e : ents) {
                    if (!e.screenValid) continue;
                    RadarDot d;
                    d.x = e.screen.x; d.y = e.screen.y;
                    d.dist = e.dist;
                    d.occluded = e.occluded;
                    d.target = found && e.addr == best.addr;
                    fs.dots.push_back(d);
                }
                rt.setFrameSnapshot(fs);
                lastSnap = steady_clock::now();
            }
        }

        // ---- fps / status ----
        ++frameCount;
        const auto now = steady_clock::now();
        if (duration_cast<milliseconds>(now - fpsStart).count() >= 1000) {
            fps = static_cast<float>(frameCount);
            frameCount = 0;
            fpsStart = now;
        }
        if (duration_cast<milliseconds>(now - lastStatus).count() >= 200) {
            Status s;
            s.attached = true; s.offsetsOk = true;
            s.entities = static_cast<int>(ents.size());
            s.hasTarget = found;
            s.targetDist = found ? best.dist : 0.f;
            s.targetHealth = found ? static_cast<int>(best.hp) : 0;
            s.fps = fps;
            s.message = local ? "" : "local player not identified yet";
            rt.setStatus(s);
            { static int hb = 0; if (++hb >= 5) { hb = 0; log_::info("loop heartbeat ents=%d local=%d", s.entities, local ? 1 : 0); } }
            lastStatus = now;
        }

        if (cfg.verbose && duration_cast<milliseconds>(now - lastDebug).count() > 500) {
            if (local) log_::debug("LOCAL idx=%d flags=0x%X team=%d hero=0x%04X", (int)(local - ents.data()), local->flags, local->team, local->heroId);
            log_::debug("CAM world=(%.2f,%.2f,%.2f) view=[%.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f]", camWorld.x, camWorld.y, camWorld.z,
                view.m[0], view.m[1], view.m[2], view.m[3], view.m[4], view.m[5], view.m[6], view.m[7], view.m[8], view.m[9], view.m[10], view.m[11], view.m[12], view.m[13], view.m[14], view.m[15]);
            if (fr.focalPx > 1.f) log_::debug("FOCAL px=%.1f  vfov=%.2f deg (from proj)", fr.focalPx, 2.0 * std::atan(screenH * 0.5 / fr.focalPx) * math::kRad2Deg);
            for (size_t di = 0; di < ents.size() && di < 14; ++di) { const auto& de = ents[di];
                const float dH = std::sqrt((de.pos.x - camRow.x) * (de.pos.x - camRow.x) + (de.pos.z - camRow.z) * (de.pos.z - camRow.z));
                log_::debug("  e%zu 0x%llX uid=%u uEnt=%u team=%d fl=0x%X hp=%.0f/%.0f hb=%.0f/%.0f pos=(%.1f,%.1f,%.1f) scr=(%.0f,%.0f) loc=%d dH=%.2f dy=%.2f", di, (unsigned long long)de.addr, de.uid, de.uidEnt, de.team, de.flags, de.hp, de.hpMax, de.hpBase, de.hpBaseMax, de.pos.x, de.pos.y, de.pos.z, de.screen.x, de.screen.y, de.isLocal ? 1 : 0, dH, de.pos.y - camRow.y); }
            log_::debug("ents=%zu local=%s uid=%u team=%d pos=(%.2f,%.2f,%.2f) found=%d",
                        ents.size(), local ? "yes" : "no",
                        static_cast<unsigned>(localUid),
                        local ? local->team : -1,
                        local ? local->pos.x : 0.f, local ? local->pos.y : 0.f, local ? local->pos.z : 0.f,
                        found ? 1 : 0);
            log_::debug("aimKey=%d found=%d  mouse: L=%d R=%d M=%d X1=%d X2=%d", aimKeyHeld ? 1 : 0, found ? 1 : 0, keyDown(1) ? 1 : 0, keyDown(2) ? 1 : 0, keyDown(4) ? 1 : 0, keyDown(5) ? 1 : 0, keyDown(6) ? 1 : 0);
            lastDebug = now;
        }

        // ---- frame pacing ----
        const auto budget  = microseconds(1000000 / std::max(1, cfg.pollHz));
        const auto elapsed = duration_cast<microseconds>(steady_clock::now() - t0);
        const int extraMs = humanizer.uniformInt(cfg.delayMinMs, cfg.delayMaxMs);
        if (elapsed < budget) {
            std::this_thread::sleep_for((budget - elapsed) + microseconds(extraMs * 1000));
        } else if (extraMs > 0) {
            std::this_thread::sleep_for(microseconds(extraMs * 1000));
        }
    }

    overlay.stop();
    log_::info("aim loop stopped");
    return 0;
}
