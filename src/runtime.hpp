#pragma once
#include <atomic>
#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "config.hpp"
#include "profiles.hpp"

// -----------------------------------------------------------------------------
//  Runtime - shared state between the GUI thread and the aim loop thread.
// -----------------------------------------------------------------------------
struct Status {
    bool        attached     = false;
    bool        offsetsOk    = false;
    int         entities     = 0;
    bool        hasTarget    = false;
    float       targetDist   = 0.f;
    int         targetHealth = 0;
    float       fps          = 0.f;
    std::string message; // last message / error
};

// One dot in the live target radar (aim_loop publishes it every frame).
struct RadarDot {
    float x = 0.f;      // screen px
    float y = 0.f;
    float dist = 0.f;
    bool  occluded = false;
    bool  target = false;
};

// Live frame snapshot for the GUI radar / stats (GUI-only data, never read by aim logic).
struct FrameSnapshot {
    bool  valid      = false;   // snapshot was updated recently
    int   entities   = 0;
    float loopHz     = 0.f;
    float fovRadiusPx = 0.f;    // pixel radius of the FOV circle at the screen center
    float centerX = 960.f, centerY = 540.f;   // actual screen center (for radar mapping)
    float targetDist = 0.f;
    int   targetHp   = 0;
    std::vector<RadarDot> dots;
    unsigned long long stamp = 0;  // GetTickCount64 of the last publish
};

// Last verify (ow2_offsets --verify) result as reported by the GUI.
struct VerifyInfo {
    bool        ran      = false;
    bool        ok       = false;
    int         okCount  = 0;
    int         suspect  = 0;
    int         fail     = 0;
    unsigned long long when = 0;      // GetTickCount64 of the last run
    std::string firstFail;            // name of the first failing check (empty = none)
};

struct Runtime {
    std::mutex            cfgMtx;
    Config                cfg;
    std::atomic<uint32_t> cfgVersion{ 0 };

    std::atomic<bool> aimEnabled{ true };
    std::atomic<bool> overlayVisible{ true };  // show the FOV circle (F6 / toggle)
    std::atomic<bool> stop{ false };
    std::atomic<uint32_t> heroId{ 0 };         // current player hero id (0 = unknown / in menu)

    // stall watchdog
    std::atomic<uint32_t> guiTid{ 0 }, loopTid{ 0 };
    std::atomic<uint32_t> guiTick{ 0 }, loopTick{ 0 };

    // ---- per-hero profiles ----
    std::mutex   profMtx;
    Config       baseCfg;                      // default tuning (config.ini)
    ProfileStore profiles;                     // per-hero profiles (profiles.ini)
    std::string  profilesPath = "profiles.ini";

    std::mutex statusMtx;
    Status     status;

    // ---- live frame snapshot for the GUI radar (published by aim_loop) ----
    std::mutex    frameMtx;
    FrameSnapshot frameSnap;

    // ---- last verify result for the HEALTH page ----
    std::mutex  verifyMtx;
    VerifyInfo  verifyInfo;

    std::string configPath = "config.ini";

    Config snapshotCfg() {
        std::lock_guard<std::mutex> lk(cfgMtx);
        return cfg;
    }

    void setCfg(const Config& c) {
        {
            std::lock_guard<std::mutex> lk(cfgMtx);
            cfg = c;
        }
        cfgVersion.fetch_add(1);
    }

    // ---- per-hero profiles ----
    void setBaseCfg(const Config& c) {
        std::lock_guard<std::mutex> lk(profMtx);
        baseCfg = c;
    }

    Config snapshotBase() {
        std::lock_guard<std::mutex> lk(profMtx);
        return baseCfg;
    }

    bool hasHeroProfile(uint32_t id) {
        std::lock_guard<std::mutex> lk(profMtx);
        return profiles.has(id);
    }

    // Tuning shown in the UI (id = 0 means default)
    Config snapshotProfile(uint32_t id) {
        std::lock_guard<std::mutex> lk(profMtx);
        if (id == 0) return tuningOf(baseCfg);
        const Config* p = profiles.find(id);
        return p ? *p : tuningOf(baseCfg);
    }

    // Set the tuning (id = 0 means default) and recompute the effective config
    void setProfile(uint32_t id, const Config& tune) {
        {
            std::lock_guard<std::mutex> lk(profMtx);
            if (id == 0) applyTuning(baseCfg, tune);
            else         profiles.set(id, tune);
        }
        refreshEffective();
    }

    // Effective config = default tuning + (if present) the current hero's tuning
    bool refreshEffective() {
        const uint32_t live = heroId.load();
        Config eff = snapshotCfg();
        bool found = false;
        {
            std::lock_guard<std::mutex> lk(profMtx);
            applyTuning(eff, baseCfg);
            eff.guiStyle = baseCfg.guiStyle;
            if (live != 0) {
                const Config* p = profiles.find(live);
                if (p) { applyTuning(eff, *p); found = true; }
            }
        }
        setCfg(eff);
        return found;
    }

    bool saveBase() {
        Config b = snapshotBase();
        return b.save(configPath);
    }

    bool saveProfiles() {
        std::lock_guard<std::mutex> lk(profMtx);
        return profiles.save(profilesPath);
    }

    // Reload config.ini + profiles.ini from disk
    bool reloadFromDisk() {
        Config c;
        if (!c.load(configPath)) return false;
        {
            std::lock_guard<std::mutex> lk(profMtx);
            baseCfg = c;
            profiles.load(profilesPath);
        }
        refreshEffective();
        return true;
    }

    void setStatus(const Status& s) {
        std::lock_guard<std::mutex> lk(statusMtx);
        status = s;
    }

    Status snapshotStatus() {
        std::lock_guard<std::mutex> lk(statusMtx);
        return status;
    }

    void setMessage(const std::string& m) {
        std::lock_guard<std::mutex> lk(statusMtx);
        status.message = m;
    }

    // ---- live frame snapshot ----
    void setFrameSnapshot(const FrameSnapshot& s) {
        std::lock_guard<std::mutex> lk(frameMtx);
        frameSnap = s;
    }
    FrameSnapshot snapshotFrame() {
        std::lock_guard<std::mutex> lk(frameMtx);
        return frameSnap;
    }

    // ---- verify info ----
    void setVerifyInfo(const VerifyInfo& v) {
        std::lock_guard<std::mutex> lk(verifyMtx);
        verifyInfo = v;
    }
    VerifyInfo snapshotVerify() {
        std::lock_guard<std::mutex> lk(verifyMtx);
        return verifyInfo;
    }
};
