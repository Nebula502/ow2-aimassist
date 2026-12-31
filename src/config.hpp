#pragma once
#include <cstdint>
#include <string>

struct Config {
    // --- target selection ---
    float fovDegrees         = 2.0f;   // FOV half-angle around the screen center (degrees)
    float gameFovDegrees     = 70.0f;  // needs verification — vertical FOV of the game
    int   targetMode         = 0;      // 0 = closest to crosshair | 1 = closest distance | 2 = lowest health
    float maxAimDistance     = 200.f;  // needs verification — game units

    // --- smoothing / humanization ---
    float smoothFactor       = 0.07f;  // 0..1 fraction corrected per frame (0.07 = very smooth)
    float maxStepPixels      = 4.0f;   // max movement per frame in pixels
    float jitterSigma        = 0.7f;   // random jitter in pixels
    float aimNoiseDeg        = 0.10f;  // angle noise (degrees) — 0 = disabled
    int   delayMinMs         = 1;      // extra random delay between frames
    int   delayMaxMs         = 4;

    // --- keys (virtual-key codes) ---
    int   aimKey             = 0x05;   // VK_XBUTTON1
    int   panicKey           = 0x76;   // VK_F7
    int   toggleKey          = 0x77;   // VK_F8
    int   reloadKey          = 0x78;   // VK_F9
    int   overlayKey         = 0x75;   // VK_F6 — show/hide the FOV circle

    // --- misc ---
    int   pollHz             = 200;
    bool  overlay            = true;
    bool  angleMode          = false;  // false = pixel (recommended) | true = angle
    float angleScale         = 5.0f;   // angle mode: mouse counts per degree
    float pixelToMouseScale  = 0.35f;  // needs verification — screen px -> mouse counts
    bool  verbose            = false;
    int   guiStyle           = 0;      // UI theme: 0 = JINX · 1 = AKALI
    bool  visibility         = true;   // wall check (GetPixel): ignore targets behind walls

    bool load(const std::string& path);
    bool save(const std::string& path) const;

    // Applies one key/value pair (same key names as config.ini) — returns true if the key is known.
    bool setKey(const std::string& key, const std::string& val);
    // Writes all fields to a stream in config.ini format.
    void writeAll(std::ostream& out) const;
    // Clamps values to safe ranges (called after loading).
    void clampValues();
};
