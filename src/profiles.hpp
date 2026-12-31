#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "config.hpp"

// =============================================================================
//  profiles.hpp — بروفايلات الشخصيات (إعدادات ضبط منفصلة لكل شخصية)
//
//  الملف: profiles.ini (يمين config.ini)
//      [hero_0x006E]
//      fov_degrees = 12
//      smooth_factor = 0.12
//      ...
//
//  حقول الضبط فقط هي اللي تتخزّن لكل شخصية (المفاتيح/الـ overlay/الـ verbose تبقى عامة).
// =============================================================================

// نسخة من c تحمل حقول الضبط فقط (المفاتيح/العامة تأخذ القيم الافتراضية).
Config tuningOf(const Config& c);

// انسخ حقول الضبط من src إلى dst (يبقي المفاتيح والإعدادات العامة في dst كما هي).
void applyTuning(Config& dst, const Config& src);

struct ProfileStore {
    std::map<uint32_t, Config> heroes;

    bool load(const std::string& path);
    bool save(const std::string& path) const;

    const Config* find(uint32_t id) const;
    void set(uint32_t id, const Config& tune);
    bool has(uint32_t id) const { return heroes.find(id) != heroes.end(); }
    std::vector<uint32_t> ids() const;
};
