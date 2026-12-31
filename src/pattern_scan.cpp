#include "pattern_scan.hpp"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace {

struct ParsedPattern {
    std::vector<uint8_t> bytes;
    std::vector<bool>    mask; // true = byte must match, false = wildcard
    bool valid = false;
};

ParsedPattern parsePattern(const char* pattern) {
    ParsedPattern p;
    if (!pattern) return p;

    const size_t len = std::strlen(pattern);
    size_t i = 0;

    while (i < len) {
        while (i < len && (pattern[i] == ' ' || pattern[i] == '\t' || pattern[i] == '\n' || pattern[i] == '\r')) ++i;
        if (i >= len) break;

        if (pattern[i] == '?' || pattern[i] == 'x' || pattern[i] == 'X') {
            // wildcard: ? or ??
            p.bytes.push_back(0);
            p.mask.push_back(false);
            ++i;
            if (i < len && (pattern[i] == '?')) ++i;
        } else {
            if (i + 1 >= len) return ParsedPattern{};
            char buf[3] = { pattern[i], pattern[i + 1], 0 };
            char* end = nullptr;
            const long v = std::strtol(buf, &end, 16);
            if (end != buf + 2) return ParsedPattern{};
            p.bytes.push_back(static_cast<uint8_t>(v));
            p.mask.push_back(true);
            i += 2;
        }

        while (i < len && (pattern[i] == ' ' || pattern[i] == '\t' || pattern[i] == '\n' || pattern[i] == '\r')) ++i;
    }

    p.valid = !p.bytes.empty();
    return p;
}

} // namespace

namespace pattern {

std::optional<uintptr_t> scanRange(const Process& proc, uintptr_t base, size_t size, const char* pattern) {
    const ParsedPattern p = parsePattern(pattern);
    if (!p.valid || size == 0) return std::nullopt;

    const size_t patLen = p.bytes.size();
    if (patLen > size) return std::nullopt;

    const size_t chunk = 8u * 1024u * 1024u;
    std::vector<uint8_t> buffer(chunk + patLen);

    uintptr_t cursor   = base;
    const uintptr_t end = base + size;

    while (cursor < end) {
        const size_t remaining = static_cast<size_t>(end - cursor);
        const size_t toRead = std::min(chunk + patLen, remaining);

        if (!proc.readBytes(cursor, buffer.data(), toRead)) {
            // read in chunks (4KB) so a bad page does not abort everything
            cursor += 0x1000;
            continue;
        }

        if (toRead >= patLen) {
            const size_t limit = toRead - patLen;
            for (size_t off = 0; off <= limit; ++off) {
                bool match = true;
                for (size_t j = 0; j < patLen; ++j) {
                    if (p.mask[j] && buffer[off + j] != p.bytes[j]) {
                        match = false;
                        break;
                    }
                }
                if (match) {
                    return cursor + off;
                }
            }
        }

        cursor += chunk;
    }

    return std::nullopt;
}

std::optional<uintptr_t> scanModule(const Process& proc, const std::wstring& module, const char* pattern) {
    if (!pattern || !*pattern) return std::nullopt;

    const auto base = proc.moduleBase(module);
    const auto size = proc.moduleSize(module);
    if (!base || !size) return std::nullopt;

    return scanRange(proc, *base, *size, pattern);
}

std::optional<uintptr_t> resolveRipRelative(const Process& proc, uintptr_t instructionAddr,
                                            int dispOffset, int dispSize) {
    if (dispSize != 4) return std::nullopt;

    int32_t disp = 0;
    if (!proc.read<int32_t>(instructionAddr + static_cast<uintptr_t>(dispOffset), disp)) {
        return std::nullopt;
    }

    // RIP-relative address = instruction address + instruction length.
    // The disp32 is at dispOffset + 4 inside the pattern (e.g. 48 8B 05 disp32).
    const uintptr_t nextInstr = instructionAddr + static_cast<uintptr_t>(dispOffset) + 4;
    return static_cast<uintptr_t>(static_cast<int64_t>(nextInstr) + static_cast<int64_t>(disp));
}

} // namespace pattern
