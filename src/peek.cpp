// =============================================================================
//  peek.cpp - ow2_peek: read-only memory peek around an address (no debugger)
// =============================================================================
//  Usage:
//    ow2_peek --base [--proc Overwatch.exe]          - print the module base
//    ow2_peek <hex_addr> [size=0x400] [--proc name]  - dump memory:
//        offset | hex | int32 | float | qword (as pointer)
//
//  Opens the process with PROCESS_VM_READ | PROCESS_QUERY_INFORMATION only.
//  Not the same as CE "Dissect data" and it uses no debugger.
// =============================================================================

#include "process.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace {

std::wstring toWide(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    if (n <= 0) return {};
    std::wstring w(static_cast<size_t>(n - 1), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, w.data(), n);
    return w;
}

std::string toUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string s(static_cast<size_t>(n - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, s.data(), n, nullptr, nullptr);
    return s;
}

bool looksLikePointer(uint64_t v) {
    // valid user-mode pointer (not a kernel address)
    return v > 0x100000000ULL && v < 0x7FFFFFFFFFFFULL;
}

void usage() {
    printf("usage:\n");
    printf("  ow2_peek --base [--proc Overwatch.exe]\n");
    printf("  ow2_peek <hex_addr> [size=0x400] [--proc name]\n");
    printf("  ow2_peek --list <file_with_hex_addrs> [--proc name]\n");
    printf("  ow2_peek --ptrscan <hex_addr> [depth=4] [maxoff=0x1000] [--proc name]\n");
    printf("  ow2_peek --find-entities [--proc name]\n");
}

// ---------------------------------------------------------------------------
// Saves a snapshot of the address range to a binary blob + a plain text dump
// ---------------------------------------------------------------------------
struct SnapChunk { uintptr_t base; size_t size; size_t off; };

struct Snapshot {
    std::vector<uint8_t> data;
    std::vector<SnapChunk> chunks;

    bool read(uintptr_t addr, void* out, size_t n) const {
        if (chunks.empty()) return false;
        size_t lo = 0, hi = chunks.size();
        while (lo + 1 < hi) {
            const size_t mid = (lo + hi) / 2;
            if (chunks[mid].base <= addr) lo = mid; else hi = mid;
        }
        const SnapChunk& c = chunks[lo];
        if (addr < c.base || addr + n > c.base + c.size) return false;
        std::memcpy(out, data.data() + c.off + (addr - c.base), n);
        return true;
    }

    template <typename T>
    bool rd(uintptr_t addr, T& v) const { return read(addr, &v, sizeof(T)); }
};

static Snapshot buildSnapshot(Process& proc) {
    Snapshot s;

    // Paging in memory: if a page fails, fill with 0 (still a safe read)
    size_t total = 0;
    {
        uintptr_t a = 0x10000;
        MEMORY_BASIC_INFORMATION m{};
        while (VirtualQueryEx(proc.handle(), reinterpret_cast<LPCVOID>(a), &m, sizeof(m))) {
            const uintptr_t rb = reinterpret_cast<uintptr_t>(m.BaseAddress);
            const bool wr = (m.Protect & (PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READWRITE)) != 0;
            if (m.State == MEM_COMMIT && wr && !(m.Protect & PAGE_GUARD) && m.RegionSize > 0) total += m.RegionSize;
            const uintptr_t nx = rb + m.RegionSize;
            if (nx <= a) break;
            a = nx;
        }
        s.data.reserve(total);
        s.chunks.reserve(total / 0x10000 + 16);
    }

    uintptr_t addr = 0x10000;
    MEMORY_BASIC_INFORMATION mbi{};
    while (VirtualQueryEx(proc.handle(), reinterpret_cast<LPCVOID>(addr), &mbi, sizeof(mbi))) {
        const uintptr_t regBase = reinterpret_cast<uintptr_t>(mbi.BaseAddress);
        const size_t regSize = mbi.RegionSize;
        const bool wr = (mbi.Protect & (PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READWRITE)) != 0;
        if (mbi.State == MEM_COMMIT && wr && !(mbi.Protect & PAGE_GUARD) && regSize > 0) {
            const size_t CH = 0x10000;
            for (size_t o = 0; o < regSize; o += CH) {
                const size_t n = (std::min)(CH, regSize - o);
                std::vector<uint8_t> buf(n);
                SIZE_T got = 0;
                if (ReadProcessMemory(proc.handle(), reinterpret_cast<LPCVOID>(regBase + o), buf.data(), n, &got) && got == n) {
                    s.chunks.push_back({ regBase + o, n, s.data.size() });
                    s.data.insert(s.data.end(), buf.begin(), buf.end());
                }
            }
        }
        const uintptr_t nextA = regBase + regSize;
        if (nextA <= addr) break;
        addr = nextA;
    }
    std::sort(s.chunks.begin(), s.chunks.end(), [](const SnapChunk& a, const SnapChunk& b) { return a.base < b.base; });
    return s;
}

static inline bool plausiblePtr(uint64_t v) { return v >= 0x10000 && v < 0x7FFFFFFFFFFFULL; }

// ---------------------------------------------------------------------------
//  find-entities: scans .data/.text of OW2 (encrypted Components) for entity structures
//    quick filter: [e+0x110] has bit 0x3B (Health) + [e+0x80] is a valid pointer + [e+0x138] uid
//    entities are {entity_ptr, pad} entries (16 bytes each)
// ---------------------------------------------------------------------------
static inline uint64_t rotr64(uint64_t v, int n) { return (v >> n) | (v << (64 - n)); }

static inline int popcnt64(uint64_t x) {
    int c = 0;
    while (x) { x &= x - 1; ++c; }
    return c;
}

// --ent <addr> : dump the components of one entity (for debugging)
static int dumpEntity(Process& proc, const std::wstring& modName, uintptr_t ent) {
    const auto mb = proc.moduleBase(modName);
    const uintptr_t modBase = mb ? *mb : 0;
    if (!modBase) { printf("moduleBase failed\n"); return 1; }

    uint64_t keyA = 0, ckey = 0; uint8_t cbkey = 0;
    proc.read<uint64_t>(modBase + 0x3CE9C58, keyA);
    if (keyA) proc.read<uint64_t>(keyA + 0x160, ckey);
    proc.read<uint8_t>(modBase + 0x39B2B70, cbkey);

    uint64_t tbl = 0;
    proc.read<uint64_t>(ent + 0x80, tbl);
    printf("ent 0x%llX  table=0x%llX  key=0x%llX bkey=0x%X\n",
           (unsigned long long)ent, (unsigned long long)tbl,
           (unsigned long long)ckey, (unsigned)cbkey);

    int found = 0;
    for (int comp = 0; comp < 256; ++comp) {
        const uint32_t group = (uint32_t)comp >> 6;
        const uint64_t bitMask = 1ULL << (comp & 0x3F);
        uint64_t bitmap = 0;
        if (!proc.read<uint64_t>(ent + 0x110 + group * 8, bitmap)) continue;
        if (!(bitmap & bitMask)) continue;
        uint8_t idx8 = 0;
        if (!proc.read<uint8_t>(ent + 0x130 + group, idx8)) continue;
        const uint64_t finalIdx = idx8 + popcnt64(bitmap & (bitMask - 1));
        uint64_t enc = 0;
        if (!proc.read<uint64_t>(tbl + finalIdx * 8, enc) || !enc) continue;

        uint64_t x = enc;
        x ^= 0x94DB36170FFAB21EULL;
        x += 0x463E2BD6088F846BULL;
        x = rotr64(x, 34);
        x += 0x4BEC3AE71AADD6B2ULL;
        x = rotr64(x, 46);
        x ^= (uint64_t)cbkey;
        x ^= ckey;
        x = rotr64(x, 59);

        ++found;
        printf("  comp 0x%02X -> 0x%llX", comp, (unsigned long long)x);
        // component offset: current known
        if (comp == 0x20) { uint32_t t = 0; if (proc.read<uint32_t>(x + 0x58, t)) printf("   teamFlags=0x%X", t); }
        if (comp == 0x3A) {
            float a = 0, b = 0;
            proc.read<float>(x + 0xE0, a); proc.read<float>(x + 0xE4, b);
            printf("   f[E0]=%g f[E4]=%g", a, b);
        }
        if (comp == 0x04) {
            float p0 = 0, p1 = 0, p2 = 0;
            proc.read<float>(x + 0x200, p0); proc.read<float>(x + 0x204, p1); proc.read<float>(x + 0x208, p2);
            printf("   pos(200)=%g,%g,%g", p0, p1, p2);
        }
        if (comp == 0x2F) {
            uint64_t rp = 0; proc.read<uint64_t>(x + 0x888, rp);
            if (rp) { float rx = 0; proc.read<float>(rp + 0x90C, rx); printf("   rot.x(908..)=%g", rx); }
        }
        if (comp == 0x34) { uint32_t uid = 0; if (proc.read<uint32_t>(x + 0xD4, uid)) printf("   uid=0x%X", uid); }
        printf("\n");
        if (found > 80) break;
    }
    printf("total comps: %d\n", found);
    return 0;
}

static int findRefs(Process& proc, const std::wstring& modName, uintptr_t target) {
    const auto mb = proc.moduleBase(modName);
    const auto ms = proc.moduleSize(modName);
    const uintptr_t modBase = mb ? *mb : 0;
    const size_t    modSize = ms ? *ms : 0;

    Snapshot s = buildSnapshot(proc);
    printf("snapshot %.1f MB, looking for refs to 0x%llX\n",
           s.data.size() / 1048576.0, static_cast<unsigned long long>(target));

    size_t hits = 0;
    for (const auto& c : s.chunks) {
        const uint8_t* p = s.data.data() + c.off;
        const size_t n = c.size / 8 * 8;
        for (size_t i = 0; i < n; i += 8) {
            uint64_t v; std::memcpy(&v, p + i, 8);
            if (v == static_cast<uint64_t>(target)) {
                const uintptr_t slot = c.base + i;
                ++hits;
                if (modBase && slot >= modBase && slot < modBase + modSize)
                    printf("  STATIC  Overwatch.exe+0x%llX\n", (unsigned long long)(slot - modBase));
                else
                    printf("  0x%llX\n", (unsigned long long)slot);
                if (hits > 200) return 0;
            }
        }
    }
    printf("total refs (writable snapshot): %zu\n", hits);

    // Pointer-value scan: every page mapped in the process (read-only) where a qword == target
    {
        size_t extra = 0;
        uintptr_t a = 0x10000;
        MEMORY_BASIC_INFORMATION m{};
        std::vector<uint8_t> buf(0x100000);
        while (VirtualQueryEx(proc.handle(), reinterpret_cast<LPCVOID>(a), &m, sizeof(m))) {
            const uintptr_t rb = reinterpret_cast<uintptr_t>(m.BaseAddress);
            const size_t rs = m.RegionSize;
            const bool readable = (m.Protect &
                (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ |
                 PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) != 0;
            if (m.State == MEM_COMMIT && readable && !(m.Protect & PAGE_GUARD) && rs > 0) {
                for (size_t o = 0; o < rs; o += 0x100000) {
                    const size_t n = (std::min)(static_cast<size_t>(0x100000), rs - o);
                    SIZE_T got = 0;
                    if (ReadProcessMemory(proc.handle(), reinterpret_cast<LPCVOID>(rb + o), buf.data(), n, &got) && got == n) {
                        for (size_t i = 0; i + 8 <= n; i += 8) {
                            uint64_t v; std::memcpy(&v, buf.data() + i, 8);
                            if (v == static_cast<uint64_t>(target)) {
                                ++extra;
                                const uintptr_t slot = rb + o + i;
                                if (modBase && slot >= modBase && slot < modBase + modSize)
                                    printf("  STATIC  Overwatch.exe+0x%llX\n", (unsigned long long)(slot - modBase));
                                else
                                    printf("  0x%llX\n", (unsigned long long)slot);
                                if (extra > 100) return 0;
                            }
                        }
                    }
                }
            }
            const uintptr_t nx = rb + rs;
            if (nx <= a) break;
            a = nx;
        }
        printf("extra refs (all memory): %zu\n", extra);
    }
    return 0;
}

static int findEntities(Process& proc, const std::wstring& modName) {
    const auto mb = proc.moduleBase(modName);
    const auto ms = proc.moduleSize(modName);
    const uintptr_t modBase = mb ? *mb : 0;
    const size_t    modSize = ms ? *ms : 0;
    if (!modBase) { printf("moduleBase failed\n"); return 1; }

    Snapshot s = buildSnapshot(proc);
    printf("snapshot %.1f MB in %zu chunks\n", s.data.size() / 1048576.0, s.chunks.size());
    if (s.chunks.empty()) return 1;

    std::unordered_set<uint64_t> ent;
    size_t plausibleCount = 0;

    for (const auto& c : s.chunks) {
        const uint8_t* p = s.data.data() + c.off;
        const size_t n = c.size / 8 * 8;
        for (size_t i = 0; i < n; i += 8) {
            uint64_t v; std::memcpy(&v, p + i, 8);
            if (!plausiblePtr(v)) continue;
            ++plausibleCount;
            if (ent.count(v)) continue;
            uint64_t bm = 0;
            if (!s.rd(v + 0x110, bm)) continue;
            if ((bm & (1ULL << 0x3A)) == 0) continue;   // health (needed)
            if (popcnt64(bm) < 3) continue;
            uint64_t tbl = 0;
            if (!s.rd(v + 0x80, tbl) || !plausiblePtr(tbl)) continue;
            uint32_t uid = 0;
            if (!s.rd(v + 0x138, uid)) continue;
            ent.insert(v);
        }
    }
    printf("plausible pointers=%zu   entity-like candidates=%zu\n", plausibleCount, ent.size());

    if (ent.empty()) return 2;

    // ---- candidate offsets: from the health pools of build 2.26.0.1.156318 ----
    //   key  = [ [base+0x3CE9C58] + 0x160 ]
    //   bkey = byte [base+0x39B2B70]
    //   decrypt: v^=0x94DB36170FFAB21E; v+=0x463E2BD6088F846B; rotr 34;
    //            v+=0x4BEC3AE71AADD6B2; rotr 46; v^=bkey; v^=key; rotr 59
    uint64_t keyA = 0, ckey = 0;
    uint8_t cbkey = 0;
    if (!s.rd(modBase + 0x3CE9C58, keyA)) proc.read<uint64_t>(modBase + 0x3CE9C58, keyA);
    if (keyA) { if (!s.rd(keyA + 0x160, ckey)) proc.read<uint64_t>(keyA + 0x160, ckey); }
    if (!s.rd(modBase + 0x39B2B70, cbkey)) proc.read<uint8_t>(modBase + 0x39B2B70, cbkey);
    printf("comp keys: keyA=0x%llX key=0x%llX bkey=0x%X\n",
           (unsigned long long)keyA, (unsigned long long)ckey, (unsigned)cbkey);

    {
        std::unordered_set<uint64_t> good;
        size_t decPlausible = 0, dbgShown = 0;
        for (uint64_t v : ent) {
            uint64_t bm = 0, tbl = 0;
            if (!s.rd(v + 0x110, bm)) continue;
            if (!s.rd(v + 0x80, tbl)) continue;
            uint8_t idx8 = 0;
            if (!s.rd(v + 0x130, idx8)) continue;
            const uint64_t bitMask = 1ULL << 0x3A;
            if (!(bm & bitMask)) continue;
            const uint64_t finalIdx = idx8 + popcnt64(bm & (bitMask - 1));
            uint64_t enc = 0;
            if (!s.rd(tbl + finalIdx * 8, enc) || enc == 0) continue;

            uint64_t x = enc;
            x ^= 0x94DB36170FFAB21EULL;
            x += 0x463E2BD6088F846BULL;
            x = rotr64(x, 34);
            x += 0x4BEC3AE71AADD6B2ULL;
            x = rotr64(x, 46);
            x ^= (uint64_t)cbkey;
            x ^= ckey;
            x = rotr64(x, 59);

            if (x < 0x10000 || x >= 0x7FFFFFFFFFFFULL) continue;

            ++decPlausible;
            float a = 0, b = 0, c = 0;
            const bool ok1 = s.rd(x + 0xE0, a) && s.rd(x + 0xE4, b);
            const bool ok2 = s.rd(x + 0xDC, c);
            if (dbgShown < 12) {
                ++dbgShown;
                printf("  dbg: ent 0x%llX -> comp 0x%llX  a(E0)=%g b(E4)=%g c(DC)=%g\n",
                       (unsigned long long)v, (unsigned long long)x, a, b, c);
            }
            bool valid = false;
            // candidate 1: max@E0, hp@E4
            if (ok1 && a > 1.f && a < 2000.f && b >= -1.f && b <= a + 1.f) valid = true;
            // candidate 2: hp@E0, max@DC
            if (!valid && ok1 && ok2 && c > 1.f && c < 2000.f && a >= -1.f && a <= c + 1.f) valid = true;
            if (valid) good.insert(v);
        }
        printf("validated entities (health comp decrypt): %zu (from %zu, decPlausible=%zu)\n",
               good.size(), ent.size(), decPlausible);
        ent.swap(good);
    }

    if (ent.empty()) return 3;

    size_t printed = 0;
    for (uint64_t v : ent) {
        if (printed++ >= 16) break;
        printf("  ent 0x%llX\n", (unsigned long long)v);
    }

    // Entity {e, pad} entries
    struct Arr { uint64_t start; uint32_t count; };
    std::vector<Arr> arrs;

    for (const auto& c : s.chunks) {
        const uint8_t* p = s.data.data() + c.off;
        const size_t n = c.size / 8 * 8;
        size_t i = 0;
        while (i + 16 <= n) {
            uint64_t v; std::memcpy(&v, p + i, 8);
            if (ent.count(v)) {
                uint64_t v2; std::memcpy(&v2, p + i + 16, 8);
                if (ent.count(v2)) {
                    size_t cnt = 1;
                    size_t j = i + 16;
                    while (j + 8 <= n) {
                        uint64_t x; std::memcpy(&x, p + j, 8);
                        if (!ent.count(x)) break;
                        ++cnt;
                        j += 16;
                    }
                    if (cnt >= 4) arrs.push_back({ (uint64_t)(c.base + i), (uint32_t)cnt });
                    i = j;
                    continue;
                }
            }
            i += 8;
        }
    }

    printf("pairs-arrays found: %zu\n", arrs.size());
    for (size_t k = 0; k < arrs.size() && k < 20; ++k)
        printf("  array 0x%llX count=%u\n", (unsigned long long)arrs[k].start, arrs[k].count);

    // Valid overlapping arrays
    if (!arrs.empty()) {
        std::unordered_set<uint64_t> arrStarts;
        for (const auto& a : arrs) arrStarts.insert(a.start);

        for (const auto& c : s.chunks) {
            const uint8_t* p = s.data.data() + c.off;
            const size_t n = c.size / 8 * 8;
            for (size_t i = 0; i < n; i += 8) {
                uint64_t v; std::memcpy(&v, p + i, 8);
                if (arrStarts.count(v)) {
                    const uintptr_t slot = c.base + i;
                    const bool inMod = (modBase && slot >= modBase && slot < modBase + modSize);
                    printf("  REF %s 0x%llX -> array 0x%llX\n",
                           inMod ? "STATIC" : "heap  ",
                           static_cast<unsigned long long>(inMod ? (slot - modBase) : slot),
                           (unsigned long long)v);
                }
            }
        }
    }
    return 0;
}

struct ChunkRef { uintptr_t base; size_t size; size_t off; };

// Pointer scan: every pointer chain from a known static to target (depth up to maxDepth).
int doPtrScan(Process& proc, const std::wstring& modName, uintptr_t target, int maxDepth, uint64_t maxOff) {
    const auto mb = proc.moduleBase(modName);
    const auto ms = proc.moduleSize(modName);
    const uintptr_t modBase = mb ? *mb : 0;
    const size_t    modSize = ms ? *ms : 0;
    if (!modBase) { printf("moduleBase failed\n"); return 1; }

    std::vector<uint8_t> snap;
    std::vector<ChunkRef> chunks;
    size_t unreadable = 0;

    uintptr_t addr = 0x10000;
    MEMORY_BASIC_INFORMATION mbi{};
    while (VirtualQueryEx(proc.handle(), reinterpret_cast<LPCVOID>(addr), &mbi, sizeof(mbi))) {
        const uintptr_t regBase = reinterpret_cast<uintptr_t>(mbi.BaseAddress);
        const size_t    regSize = mbi.RegionSize;
        const bool wr = (mbi.Protect & (PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READWRITE)) != 0;
        if (mbi.State == MEM_COMMIT && wr && !(mbi.Protect & PAGE_GUARD) && regSize > 0) {
            const size_t CH = 0x10000;
            for (size_t o = 0; o < regSize; o += CH) {
                const size_t n = (std::min)(CH, regSize - o);
                std::vector<uint8_t> buf(n);
                SIZE_T got = 0;
                if (ReadProcessMemory(proc.handle(), reinterpret_cast<LPCVOID>(regBase + o), buf.data(), n, &got) && got == n) {
                    chunks.push_back({ regBase + o, n, snap.size() });
                    snap.insert(snap.end(), buf.begin(), buf.end());
                } else {
                    unreadable += n;
                }
            }
        }
        const uintptr_t nextA = regBase + regSize;
        if (nextA <= addr) break;
        addr = nextA;
    }
    printf("snapshot: %.1f MB in %zu chunks (skipped %.1f MB)\n",
           snap.size() / 1048576.0, chunks.size(), unreadable / 1048576.0);

    struct Link { uintptr_t parent; uint64_t offset; };
    std::unordered_map<uintptr_t, Link> links;
    std::vector<uint64_t> level;
    level.push_back(target);

    for (int depth = 1; depth <= maxDepth && !level.empty(); ++depth) {
        std::sort(level.begin(), level.end());

        std::vector<uintptr_t> next;
        for (const auto& c : chunks) {
            const uint8_t* p = snap.data() + c.off;
            const size_t n = c.size / 8 * 8;
            for (size_t i = 0; i < n; i += 8) {
                uint64_t v = 0;
                std::memcpy(&v, p + i, 8);
                if (v < 0x10000) continue;
                auto it = std::lower_bound(level.begin(), level.end(), v);
                if (it != level.end() && *it <= v + maxOff) {
                    const uintptr_t slot = c.base + i;
                    if (links.find(slot) == links.end()) {
                        links.emplace(slot, Link{ static_cast<uintptr_t>(*it), static_cast<uint64_t>(*it - v) });
                    }
                    next.push_back(slot);
                }
            }
        }
        std::sort(next.begin(), next.end());
        next.erase(std::unique(next.begin(), next.end()), next.end());

        size_t staticHits = 0;
        for (uintptr_t s : next) {
            if (s >= modBase && s < modBase + modSize) {
                ++staticHits;
                if (staticHits <= 80) {
                    char tmp[64];
                    std::string chain;
                    snprintf(tmp, sizeof(tmp), "Overwatch.exe+0x%llX", static_cast<unsigned long long>(s - modBase));
                    chain += tmp;
                    uintptr_t cur = s;
                    int guard = 0;
                    while (cur != target && guard++ < 12) {
                        auto itl = links.find(cur);
                        if (itl == links.end()) break;
                        snprintf(tmp, sizeof(tmp), " + 0x%llX", static_cast<unsigned long long>(itl->second.offset));
                        chain += tmp;
                        cur = itl->second.parent;
                    }
                    printf("  HIT depth %d: %s\n", depth, chain.c_str());
                }
            }
        }
        printf("depth %d: %zu candidates (%zu static hits)\n", depth, next.size(), staticHits);
        fflush(stdout);
        level.assign(next.begin(), next.end());
    }
    return 0;
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    SetConsoleOutputCP(CP_UTF8);

    std::string procName = "Overwatch.exe";
    uint64_t    addr     = 0;
    bool        haveAddr = false;
    bool        wantBase = false;
    size_t      size     = 0x400;
    std::string listFile;
    bool        ptrScan  = false;
    uint64_t    ptrTarget = 0;
    int         ptrDepth = 4;
    uint64_t    ptrMaxOff = 0x1000;
    bool        findEnt  = false;
    bool        entMode  = false;
    uint64_t    entAddr  = 0;
    bool        findRefsMode = false;
    uint64_t    refsTarget = 0;

    for (int i = 1; i < argc; ++i) {
        const std::string a = toUtf8(argv[i]);
        if (a == "--proc" && i + 1 < argc) {
            procName = toUtf8(argv[++i]);
        } else if (a == "--list" && i + 1 < argc) {
            listFile = toUtf8(argv[++i]);
        } else if (a == "--findrefs" && i + 1 < argc) {
            findRefsMode = true;
            refsTarget = std::strtoull(toUtf8(argv[++i]).c_str(), nullptr, 16);
        } else if (a == "--find-entities") {
            findEnt = true;
        } else if (a == "--ent" && i + 1 < argc) {
            entMode = true;
            entAddr = std::strtoull(toUtf8(argv[++i]).c_str(), nullptr, 16);
        } else if (a == "--ptrscan" && i + 1 < argc) {
            ptrScan = true;
            ptrTarget = std::strtoull(toUtf8(argv[++i]).c_str(), nullptr, 16);
            if (i + 1 < argc) ptrDepth = std::atoi(toUtf8(argv[++i]).c_str());
            if (i + 1 < argc) ptrMaxOff = std::strtoull(toUtf8(argv[++i]).c_str(), nullptr, 0);
        } else if (a == "--base") {
            wantBase = true;
        } else if (a == "--help" || a == "-h") {
            usage();
            return 0;
        } else if (!haveAddr) {
            addr = std::strtoull(a.c_str(), nullptr, 16);
            haveAddr = true;
        } else {
            size = static_cast<size_t>(std::strtoull(a.c_str(), nullptr, 16));
        }
    }

    if (size == 0 || size > 0x100000) size = 0x400;

    Process proc;
    std::string err;
    if (!proc.attach(toWide(procName), &err)) {
        printf("attach failed: %s\n", err.c_str());
        return 1;
    }

    // --list <file> : one address (hex) per line + modifiers float when printing
    if (!listFile.empty()) {
        FILE* f = fopen(listFile.c_str(), "r");
        if (!f) {
            printf("cannot open list file: %s\n", listFile.c_str());
            return 1;
        }
        char line[512];
        while (fgets(line, sizeof(line), f)) {
            char* p = line;
            while (*p == ' ' || *p == '\t') ++p;
            if (*p == '\0' || *p == '\n' || *p == '\r') continue;
            const uint64_t a = std::strtoull(p, nullptr, 16);
            if (a == 0) continue;
            float vals[4] = { 0.f, 0.f, 0.f, 0.f };
            if (proc.readBytes(static_cast<uintptr_t>(a), vals, sizeof(vals))) {
                printf("%llX %.7g %.7g %.7g %.7g\n",
                       static_cast<unsigned long long>(a), vals[0], vals[1], vals[2], vals[3]);
            } else {
                printf("%llX ERR ERR ERR ERR\n", static_cast<unsigned long long>(a));
            }
        }
        fclose(f);
        return 0;
    }

    if (findEnt) {
        return findEntities(proc, toWide(procName));
    }

    if (entMode) {
        if (entAddr == 0) { usage(); return 1; }
        return dumpEntity(proc, toWide(procName), static_cast<uintptr_t>(entAddr));
    }

    if (findRefsMode) {
        return findRefs(proc, toWide(procName), static_cast<uintptr_t>(refsTarget));
    }

    if (ptrScan) {
        if (ptrTarget == 0) { usage(); return 1; }
        return doPtrScan(proc, toWide(procName), static_cast<uintptr_t>(ptrTarget), ptrDepth, ptrMaxOff);
    }

    if (wantBase) {
        const auto base = proc.moduleBase(toWide(procName), &err);
        if (!base) {
            printf("moduleBase failed: %s\n", err.c_str());
            return 1;
        }
        printf("%s base = 0x%llX\n", procName.c_str(), static_cast<unsigned long long>(*base));
        return 0;
    }

    if (!haveAddr) {
        usage();
        return 1;
    }

    std::vector<uint8_t> buf(size, 0);
    if (!proc.readBytes(static_cast<uintptr_t>(addr), buf.data(), size)) {
        printf("read failed at 0x%llX (size 0x%zX) — title/addr may be stale after restart\n",
               static_cast<unsigned long long>(addr), size);
        return 2;
    }

    printf("pid=%lu  addr=0x%llX  size=0x%zX\n",
           static_cast<unsigned long>(proc.pid()),
           static_cast<unsigned long long>(addr), size);
    printf("off        hex        int32           float       qword(ptr?)\n");
    printf("------------------------------------------------------------------\n");

    for (size_t o = 0; o + 4 <= size; o += 4) {
        int32_t i32 = 0;
        float   f   = 0.f;
        std::memcpy(&i32, buf.data() + o, 4);
        std::memcpy(&f,   buf.data() + o, 4);

        char ptrs[40] = "";
        if (o + 8 <= size) {
            uint64_t q = 0;
            std::memcpy(&q, buf.data() + o, 8);
            if (looksLikePointer(q)) {
                snprintf(ptrs, sizeof(ptrs), "0x%llX", static_cast<unsigned long long>(q));
            }
        }

        // is this a "reasonable" float value? (rejects NaN/inf/huge values)
        const bool floatOk = std::isfinite(f) && std::fabs(f) < 1.0e6f && std::fabs(f) > 1.0e-6f;

        printf("+0x%04zX  %08X  %12d  %14.6g  %s%s\n",
               o, static_cast<unsigned>(i32), i32,
               floatOk ? f : 0.0,
               ptrs[0] ? ptrs : "",
               floatOk && std::fabs(f) > 0.5f && std::fabs(f) < 20000.f ? "" : "");
    }

    return 0;
}
