#include "profiles.hpp"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace {

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
    return s.substr(a, b - a);
}

void writeTuning(std::ostream& f, const Config& c) {
    f << "fov_degrees = " << c.fovDegrees << "\n";
    f << "game_fov_degrees = " << c.gameFovDegrees << "\n";
    f << "target_mode = " << c.targetMode << "\n";
    f << "max_aim_distance = " << c.maxAimDistance << "\n";
    f << "smooth_factor = " << c.smoothFactor << "\n";
    f << "max_step_pixels = " << c.maxStepPixels << "\n";
    f << "jitter_sigma = " << c.jitterSigma << "\n";
    f << "aim_noise_deg = " << c.aimNoiseDeg << "\n";
    f << "delay_min_ms = " << c.delayMinMs << "\n";
    f << "delay_max_ms = " << c.delayMaxMs << "\n";
    f << "poll_hz = " << c.pollHz << "\n";
    f << "angle_mode = " << (c.angleMode ? 1 : 0) << "\n";
    f << "angle_scale = " << c.angleScale << "\n";
    f << "pixel_to_mouse_scale = " << c.pixelToMouseScale << "\n";
    f << "visibility = " << (c.visibility ? 1 : 0) << "\n";
}

} // namespace

Config tuningOf(const Config& c) {
    Config t;
    applyTuning(t, c);
    return t;
}

void applyTuning(Config& dst, const Config& src) {
    dst.fovDegrees        = src.fovDegrees;
    dst.gameFovDegrees    = src.gameFovDegrees;
    dst.targetMode        = src.targetMode;
    dst.maxAimDistance    = src.maxAimDistance;
    dst.smoothFactor      = src.smoothFactor;
    dst.maxStepPixels     = src.maxStepPixels;
    dst.jitterSigma       = src.jitterSigma;
    dst.aimNoiseDeg       = src.aimNoiseDeg;
    dst.delayMinMs        = src.delayMinMs;
    dst.delayMaxMs        = src.delayMaxMs;
    dst.pollHz            = src.pollHz;
    dst.angleMode         = src.angleMode;
    dst.angleScale        = src.angleScale;
    dst.pixelToMouseScale = src.pixelToMouseScale;
    dst.visibility        = src.visibility;
}

bool ProfileStore::load(const std::string& path) {
    std::ifstream f(path);
    if (!f.is_open()) return false;

    heroes.clear();
    uint32_t curId = 0;
    bool inHero = false;
    std::string line;
    while (std::getline(f, line)) {
        const std::string t = trim(line);
        if (t.empty() || t[0] == '#' || t[0] == ';') continue;

        if (t.front() == '[' && t.back() == ']') {
            const std::string sec = trim(t.substr(1, t.size() - 2));
            inHero = false;
            curId  = 0;
            if (sec.rfind("hero_", 0) == 0) {
                const unsigned long v = std::strtoul(sec.c_str() + 5, nullptr, 16);
                if (v > 0 && v <= 0xFFFF) {
                    curId = static_cast<uint32_t>(v);
                    inHero = true;
                    if (!heroes.count(curId)) heroes[curId] = Config{};
                }
            }
            continue;
        }

        if (!inHero) continue;
        const size_t eq = t.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = trim(t.substr(0, eq));
        const std::string val = trim(t.substr(eq + 1));
        heroes[curId].setKey(key, val);
    }

    for (auto& kv : heroes) kv.second.clampValues();
    return true;
}

bool ProfileStore::save(const std::string& path) const {
    std::ofstream f(path);
    if (!f.is_open()) return false;

    f << "# ow2_aimassist — per-hero profiles (auto-saved)\n";
    f << "# [hero_0x006E] = Soldier: 76 (hero id from the Hero component)\n";
    for (const auto& kv : heroes) {
        char sec[32];
        std::snprintf(sec, sizeof(sec), "[hero_0x%04X]\n", kv.first);
        f << "\n" << sec;
        writeTuning(f, kv.second);
    }
    return true;
}

const Config* ProfileStore::find(uint32_t id) const {
    auto it = heroes.find(id);
    return it == heroes.end() ? nullptr : &it->second;
}

void ProfileStore::set(uint32_t id, const Config& tune) {
    heroes[id] = tuningOf(tune);
}

std::vector<uint32_t> ProfileStore::ids() const {
    std::vector<uint32_t> out;
    out.reserve(heroes.size());
    for (const auto& kv : heroes) out.push_back(kv.first);
    return out;
}
