#pragma once
#include "process.hpp"

#include <cstdint>
#include <optional>
#include <string>

namespace pattern {

// e.g. "48 8B 05 ?? ?? ?? ?? 48 89 ?? E8"
// Searches [base, base + size). Returns the first match.
// Note: ?? means "any byte" (wildcard).
std::optional<uintptr_t> scanRange(const Process& proc, uintptr_t base, size_t size, const char* pattern);

// Scans the first section of a module (reads the section list and takes the first code section).
std::optional<uintptr_t> scanModule(const Process& proc, const std::wstring& module, const char* pattern);

// Takes the result of scanModule that points at a rip-relative instruction
// (like 48 8B 05 xx xx xx xx) and resolves the absolute address it references.
// dispOffset = byte offset of the disp32 inside the pattern; dispSize = 4 typically.
std::optional<uintptr_t> resolveRipRelative(const Process& proc, uintptr_t instructionAddr,
                                            int dispOffset, int dispSize);

} // namespace pattern
