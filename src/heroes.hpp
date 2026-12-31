#pragma once
#include <cstdint>
#include <string>

// =============================================================================
//  heroes.hpp - hero_id table -> names
//  Source: hero_id table published in Hypnotic docs (docs.hypnotic.gg/overwatch/data-types)
//          + range bot names. The id is read from the Hero component (0x82, fallback 0x53)
//          at +0xD0 (u32 & 0xFFFF).
//  Note: an id missing from the table is shown as "Hero 0xXXXX".
// =============================================================================
namespace heroes {

struct Info {
    uint32_t    id;
    const char* name;
};

// The full list (sorted by id) - used to fill the profile list in the UI.
const Info* all(int& count);

// Name of the hero for a given id, or "Hero 0xXXXX" if unknown.
std::string nameOf(uint32_t id);

// Hero id from a name (case-insensitive) - for the UI search; returns 0 if not found.
uint32_t idOf(const std::string& name);

} // namespace heroes
