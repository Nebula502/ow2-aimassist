#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "config.hpp"

// =============================================================================
//  profiles.hpp - per-hero profiles (separate settings for every hero)
//
//  File: profiles.ini (next to config.ini)
//      [hero_0x006E]
//      fov_degrees = 12
//      smooth_factor = 0.12
//      ...
//
//  Only the tuning fields are stored per hero (keys / overlay / verbose stay global).
// =============================================================================

// Copy of c that carries only the tuning fields (keys / global options get defaults).
Config tuningOf(const Config& c);

// Copy the tuning fields from src into dst (keeps keys and global options in dst).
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
