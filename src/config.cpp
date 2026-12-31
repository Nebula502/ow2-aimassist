#include "config.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <ostream>
#include <sstream>

namespace {

std::string trim(const std::string& s) {
    size_t a = 0;
    size_t b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

float toFloat(const std::string& v, float def) {
    try { return std::stof(v); } catch (...) { return def; }
}

int toInt(const std::string& v, int def) {
    try { return std::stoi(v); } catch (...) { return def; }
}

bool toBool(const std::string& v, bool def) {
    const std::string t = trim(v);
    if (t == "1" || t == "true" || t == "TRUE" || t == "yes" || t == "on") return true;
    if (t == "0" || t == "false" || t == "FALSE" || t == "no" || t == "off") return false;
    return def;
}

} // namespace

bool Config::setKey(const std::string& key, const std::string& val) {
        if      (key == "fov_degrees")          fovDegrees        = toFloat(val, fovDegrees);
        else if (key == "game_fov_degrees")     gameFovDegrees    = toFloat(val, gameFovDegrees);
        else if (key == "target_mode")          targetMode        = toInt(val, targetMode);
        else if (key == "max_aim_distance")     maxAimDistance    = toFloat(val, maxAimDistance);
        else if (key == "smooth_factor")        smoothFactor      = toFloat(val, smoothFactor);
        else if (key == "max_step_pixels")      maxStepPixels     = toFloat(val, maxStepPixels);
        else if (key == "jitter_sigma")         jitterSigma       = toFloat(val, jitterSigma);
        else if (key == "aim_noise_deg")        aimNoiseDeg       = toFloat(val, aimNoiseDeg);
        else if (key == "delay_min_ms")         delayMinMs        = toInt(val, delayMinMs);
        else if (key == "delay_max_ms")         delayMaxMs        = toInt(val, delayMaxMs);
        else if (key == "aim_key")              aimKey            = toInt(val, aimKey);
        else if (key == "panic_key")            panicKey          = toInt(val, panicKey);
        else if (key == "toggle_key")           toggleKey         = toInt(val, toggleKey);
        else if (key == "reload_key")           reloadKey         = toInt(val, reloadKey);
        else if (key == "overlay_key")          overlayKey        = toInt(val, overlayKey);
        else if (key == "poll_hz")              pollHz            = toInt(val, pollHz);
        else if (key == "overlay")              overlay           = toBool(val, overlay);
        else if (key == "angle_mode")           angleMode         = toBool(val, angleMode);
        else if (key == "angle_scale")          angleScale        = toFloat(val, angleScale);
        else if (key == "pixel_to_mouse_scale") pixelToMouseScale = toFloat(val, pixelToMouseScale);
        else if (key == "verbose")              verbose           = toBool(val, verbose);
        else if (key == "gui_style")            guiStyle          = toInt(val, guiStyle);
        else if (key == "visibility")           visibility        = toBool(val, visibility);
        else return false;
        return true;
}

bool Config::load(const std::string& path) {
    std::ifstream f(path);
    if (!f.is_open()) return false;

    std::string line;
    while (std::getline(f, line)) {
        const std::string t = trim(line);
        if (t.empty() || t[0] == '#' || t[0] == ';' || t[0] == '[') continue;

        const size_t eq = t.find('=');
        if (eq == std::string::npos) continue;

        const std::string key = trim(t.substr(0, eq));
        const std::string val = trim(t.substr(eq + 1));
        setKey(key, val);
    }

    clampValues();
    return true;
}

void Config::clampValues() {
    // safety value limits
    fovDegrees     = std::clamp(fovDegrees, 0.1f, 60.f);
    gameFovDegrees = std::clamp(gameFovDegrees, 10.f, 150.f);
    smoothFactor   = std::clamp(smoothFactor, 0.01f, 1.f);
    maxStepPixels  = std::clamp(maxStepPixels, 0.5f, 200.f);
    jitterSigma    = std::clamp(jitterSigma, 0.f, 20.f);
    aimNoiseDeg    = std::clamp(aimNoiseDeg, 0.f, 10.f);
    pollHz         = std::clamp(pollHz, 10, 2000);
    angleScale     = std::clamp(angleScale, 0.05f, 100.f);   // angle mode: mouse counts per degree

    if (delayMaxMs < delayMinMs) std::swap(delayMinMs, delayMaxMs);
    if (delayMinMs < 0) delayMinMs = 0;
}

void Config::writeAll(std::ostream& f) const {
    f << "fov_degrees = " << fovDegrees << "\n";
    f << "game_fov_degrees = " << gameFovDegrees << "\n";
    f << "target_mode = " << targetMode << "\n";
    f << "max_aim_distance = " << maxAimDistance << "\n";
    f << "smooth_factor = " << smoothFactor << "\n";
    f << "max_step_pixels = " << maxStepPixels << "\n";
    f << "jitter_sigma = " << jitterSigma << "\n";
    f << "aim_noise_deg = " << aimNoiseDeg << "\n";
    f << "delay_min_ms = " << delayMinMs << "\n";
    f << "delay_max_ms = " << delayMaxMs << "\n";
    f << "aim_key = " << aimKey << "\n";
    f << "panic_key = " << panicKey << "\n";
    f << "toggle_key = " << toggleKey << "\n";
    f << "reload_key = " << reloadKey << "\n";
    f << "overlay_key = " << overlayKey << "\n";
    f << "poll_hz = " << pollHz << "\n";
    f << "overlay = " << (overlay ? 1 : 0) << "\n";
    f << "angle_mode = " << (angleMode ? 1 : 0) << "\n";
    f << "angle_scale = " << angleScale << "\n";
    f << "pixel_to_mouse_scale = " << pixelToMouseScale << "\n";
    f << "verbose = " << (verbose ? 1 : 0) << "\n";
    f << "gui_style = " << guiStyle << "\n";
    f << "visibility = " << (visibility ? 1 : 0) << "\n";
}

bool Config::save(const std::string& path) const {
    std::ofstream f(path);
    if (!f.is_open()) return false;

    f << "# auto-generated by ow2_aimassist\n";
    writeAll(f);
    return true;
}
