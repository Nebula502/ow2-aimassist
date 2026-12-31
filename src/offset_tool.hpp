#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "process.hpp"

// =============================================================================
//  offset_tool - pattern scanner over the .text section (ReadProcessMemory only)
//  rules:
//     rip_ref        : RIP-relative reference - target = match + dispOff + 4 + disp32
//     rip_deref      : like rip_ref but reads the qword at the target (pointer value)
//     literal_qword  : finds an 8-byte literal (value = that constant)
//     literal_dword  : finds a 4-byte literal
//     offset_from    : target = match + disp32 (static offset from the match)
// =============================================================================
namespace otool {

struct Section {
    uintptr_t start = 0;
    size_t    size  = 0;
    bool      ok    = false;
};

// Reads the PE headers via RPM and locates a section (e.g. ".text")
Section peSection(const Process& proc, uintptr_t moduleBase, const char* name);

struct Sig {
    std::string name;       // offset name (e.g. ENTITY_LIST)
    std::string rule;       // rip_ref | rip_deref | literal_qword | literal_dword | offset_from
    std::string pattern;    // hex bytes with ?? wildcards
    int         dispOff = -1; // byte offset of the disp32 inside the pattern
};

std::vector<Sig> loadSignatures(const std::string& path);
bool saveSignatures(const std::string& path, const std::vector<Sig>& sigs);

struct Candidate {
    uintptr_t matchAddr = 0; // address of the pattern (VA)
    uintptr_t target    = 0; // resolved target address
    uint64_t  value     = 0; // value read (rip_deref / literal)
    bool      valid     = true;
};

// Scan the pattern inside [textStart, textStart+textSize)
std::vector<Candidate> scanSig(const Process& proc, uintptr_t textStart, size_t textSize,
                               const Sig& sig, size_t maxMatches = 64);

// Rebuild signatures.ini from the current build (unique rip-relative references only)
bool generateSignatures(const Process& proc, uintptr_t moduleBase, const std::string& outPath,
                        std::string& logOut);

// Is this rule name supported?
bool ruleKnown(const std::string& rule);

} // namespace otool
