#include "verifier.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

#include "frame.hpp"
#include "heroes.hpp"
#include "offset_tool.hpp"
#include "offsets.hpp"
#include "process.hpp"

// ---- public API: last verify result (in-process, for the GUI HEALTH page) ----
static std::mutex g_verifyMtx;
static VerifyInfo g_verifyInfo;

void setLastVerifyInfo(const VerifyInfo& v) {
    std::lock_guard<std::mutex> lk(g_verifyMtx);
    g_verifyInfo = v;
}

VerifyInfo getLastVerifyInfo() {
    std::lock_guard<std::mutex> lk(g_verifyMtx);
    return g_verifyInfo;
}

// Output capture (GUI): mirrors everything written to stdout into g_capture

namespace {

std::mutex  g_outMtx;
std::string g_capture;
bool        g_captureOn = false;

void outRaw(const std::string& s) {
    std::fputs(s.c_str(), stdout);
    std::fflush(stdout);
    std::lock_guard<std::mutex> lk(g_outMtx);
    if (g_captureOn) g_capture += s;
}

void vout(const char* f, ...) {
    char buf[4096];
    va_list a;
    va_start(a, f);
    vsnprintf(buf, sizeof(buf), f, a);
    va_end(a);
    outRaw(std::string(buf));
}

std::string fmt(const char* f, ...) {
    char buf[2048];
    va_list a;
    va_start(a, f);
    vsnprintf(buf, sizeof(buf), f, a);
    va_end(a);
    return buf;
}

struct Report {
    std::vector<std::string> lines;
    int nOk = 0, nSus = 0, nFail = 0;
    std::string firstFail;   // name of the first failing check (for the GUI HEALTH page)

    void raw(const std::string& s) { lines.push_back(s); vout("%s\n", s.c_str()); }

    void check(const char* name, int level, const std::string& detail) {
        const char* tag = level == 0 ? "[OK]     " : level == 1 ? "[SUSPECT]" : "[FAIL]   ";
        if (level == 0) ++nOk; else if (level == 1) ++nSus; else ++nFail;
        if (level == 2 && firstFail.empty()) firstFail = name;
        raw(std::string(tag) + " " + name + " : " + detail);
    }

    void note(const std::string& s) { raw(std::string("         ") + s); }

    bool save(const std::string& path) const {
        std::ofstream f(path);
        if (!f.is_open()) return false;
        for (const auto& l : lines) f << l << "\n";
        return true;
    }
};

constexpr int kOk = 0, kSus = 1, kFail = 2;

bool isPow2(uint32_t v) { return v && (v & (v - 1)) == 0; }

uint64_t currentRva(const std::string& name) {
    if (name == "ENTITY_LIST")     return offsets::ENTITY_LIST;
    if (name == "ENTITY_CAPACITY") return offsets::ENTITY_CAPACITY;
    if (name == "CAMERA_ENC")      return offsets::CAMERA_ENC;
    if (name == "CLIENT_GAME")     return offsets::CLIENT_GAME;
    if (name == "GKEY_PTR")        return offsets::GKEY_PTR;
    if (name == "BYTE_KEY")        return offsets::BYTE_KEY;
    return 0;
}

// Saves the current read under a label (rva) for later comparison - snapshot
bool validateCandidate(const Process& proc, uintptr_t base, const std::string& name, uint64_t rva, std::string& note) {
    if (rva == 0 || rva >= 0x10000000ull) return false;
    const uintptr_t a = base + static_cast<uintptr_t>(rva);
    if (name == "ENTITY_LIST") {
        uint64_t ptr = 0;
        if (!proc.read<uint64_t>(a, ptr) || ptr < 0x10000) return false;
        unsigned char b[16]{};
        if (!proc.readBytes(static_cast<uintptr_t>(ptr), b, sizeof(b))) return false;
        note = fmt("ptr=0x%llX readable", static_cast<unsigned long long>(ptr));
        return true;
    }
    if (name == "ENTITY_CAPACITY") {
        uint32_t v = 0;
        if (!proc.read<uint32_t>(a, v)) return false;
        if (!isPow2(v) || v < 512 || v > 16384) return false;
        note = fmt("value=%u (power of two)", v);
        return true;
    }
    if (name == "CAMERA_ENC") {
        uint64_t enc = 0;
        if (!proc.read<uint64_t>(a, enc) || !enc) return false;
        const uint64_t dec = (enc ^ offsets::VM_XOR) + offsets::VM_ADD;
        uint64_t p1 = 0;
        if (!proc.read<uint64_t>(static_cast<uintptr_t>(dec + offsets::VM_OFF1), p1) || !p1) return false;
        note = fmt("enc=0x%llX dec ok", static_cast<unsigned long long>(enc));
        return true;
    }
    if (name == "CLIENT_GAME") {
        uint64_t p = 0;
        if (!proc.read<uint64_t>(a, p) || p < 0x10000) return false;
        uint64_t t = 0;
        if (!proc.read<uint64_t>(static_cast<uintptr_t>(p + offsets::GA_OFF1), t)) return false;
        note = fmt("ptr=0x%llX readable", static_cast<unsigned long long>(p));
        return true;
    }
    if (name == "GKEY_PTR") {
        uint64_t p = 0, k = 0;
        if (!proc.read<uint64_t>(a, p) || p < 0x10000) return false;
        if (!proc.read<uint64_t>(static_cast<uintptr_t>(p + offsets::COMP_KEY_OFF), k) || !k) return false;
        note = fmt("ptr=0x%llX key=0x%llX", static_cast<unsigned long long>(p), static_cast<unsigned long long>(k));
        return true;
    }
    if (name == "BYTE_KEY") {
        uint8_t v = 0;
        if (!proc.read<uint8_t>(a, v) || v == 0) return false;
        note = fmt("bkey=0x%02X", static_cast<unsigned>(v));
        return true;
    }
    return false;
}

uint32_t readHeroIdOf(const Process& proc, const CompKeys& keys, uintptr_t entAddr) {
    uint64_t hc = decryptComponent(proc, entAddr, offsets::COMP_HERO, keys.key, keys.bkey);
    if (hc < 0x10000) hc = decryptComponent(proc, entAddr, offsets::COMP_HERO_FALLBACK, keys.key, keys.bkey);
    if (hc < 0x10000) return 0;
    uint32_t hv = 0;
    if (!proc.read<uint32_t>(hc + offsets::OFF_HERO_ID, hv)) return 0;
    return hv & 0xFFFFu;
}

bool heroKnown(uint32_t id) {
    if (id == 0) return false;
    const std::string n = heroes::nameOf(id);
    return n.rfind("Hero 0x", 0) != 0;
}

bool attachGame(Process& proc, uintptr_t& base, std::string& err) {
    if (!proc.attach(L"Overwatch.exe", &err)) return false;
    const auto b = proc.moduleBase(L"Overwatch.exe");
    if (!b) { err = "moduleBase failed"; return false; }
    base = *b;
    return true;
}

std::vector<otool::Candidate> scanOne(const Process& proc, uintptr_t base, const otool::Section& text, const otool::Sig& s) {
    return otool::scanSig(proc, text.start, text.size, s, 64);
}

// Closest 3 candidates (by pattern match count + proximity to the expected value)
void addCandidates(Report& R, const Process& proc, uintptr_t base, const std::string& name,
                   const otool::Section& text, const std::vector<otool::Sig>& sigs,
                   const std::vector<std::vector<otool::Candidate>>& cands) {
    struct Item { uint64_t rva; std::string note; };
    std::vector<Item> items;

    for (size_t i = 0; i < sigs.size(); ++i) {
        if (sigs[i].name != name) continue;
        for (const auto& c : cands[i]) {
            if (!c.valid) continue;
            const uint64_t rva = static_cast<uint64_t>(c.target) - base;
            std::string note;
            if (validateCandidate(proc, base, name, rva, note)) items.push_back({ rva, note });
        }
    }

    // Example: try reading the ENTITY_LIST pointer from candidate offsets
    if (name == "ENTITY_CAPACITY") {
        const uintptr_t center = base + offsets::ENTITY_LIST;
        for (int64_t d = -0x200; d <= 0x200; d += 4) {
            uint32_t v = 0;
            if (!proc.read<uint32_t>(static_cast<uintptr_t>(static_cast<int64_t>(center) + d), v)) continue;
            if (!isPow2(v) || v < 512 || v > 16384) continue;
            const uint64_t rva = static_cast<uint64_t>(static_cast<int64_t>(center) + d) - base;
            items.push_back({ rva, fmt("value=%u (window near ENTITY_LIST)", v) });
        }
    }

    const uint64_t cur = currentRva(name);
    std::sort(items.begin(), items.end(), [&](const Item& a, const Item& b) {
        const uint64_t da = a.rva > cur ? a.rva - cur : cur - a.rva;
        const uint64_t db = b.rva > cur ? b.rva - cur : cur - b.rva;
        return da < db;
    });

    int shown = 0;
    uint64_t lastRva = ~0ull;
    for (const auto& it : items) {
        if (it.rva == lastRva) continue;
        lastRva = it.rva;
        R.note(fmt("cand: %s = 0x%llX -> %s", name.c_str(), static_cast<unsigned long long>(it.rva), it.note.c_str()));
        if (++shown >= 3) break;
    }
    if (shown == 0) R.note("cand: (no signature candidates found)");
    (void)text;
}

// ---------------------------------------------------------------------------
//  --verify
// ---------------------------------------------------------------------------
int doVerify(const std::string& reportPath) {
    Report R;
    SYSTEMTIME st{};
    GetLocalTime(&st);
    R.raw(fmt("ow2_aimassist offsets verifier — %04d-%02d-%02d %02d:%02d:%02d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond));
    R.raw("build: 2.26.0.1.156318");

    Process proc;
    uintptr_t base = 0;
    std::string err;
    if (!attachGame(proc, base, err)) {
        R.check("attach", kFail, "cannot attach to Overwatch.exe: " + err);
        {
            VerifyInfo vi;
            vi.ran = true; vi.ok = false; vi.okCount = 0; vi.suspect = 0; vi.fail = 1;
            vi.when = GetTickCount64(); vi.firstFail = "attach";
            setLastVerifyInfo(vi);
        }
        R.save(reportPath);
        return 1;
    }
    R.raw(fmt("attached pid=%lu base=0x%llX", static_cast<unsigned long>(proc.pid()), static_cast<unsigned long long>(base)));

    // signatures (optional)
    const auto sigs = otool::loadSignatures("signatures.ini");
    const otool::Section text = otool::peSection(proc, base, ".text");
    std::vector<std::vector<otool::Candidate>> cands(sigs.size());
    for (size_t i = 0; i < sigs.size(); ++i) {
        if (text.ok) cands[i] = scanOne(proc, base, text, sigs[i]);
    }

    // ---- comp keys ----
    CompKeys keys;
    readCompKeys(proc, base, keys);
    if (keys.ok())
        R.check("comp_keys", kOk, fmt("key=0x%llX bkey=0x%02X", static_cast<unsigned long long>(keys.key), keys.bkey));
    else
        R.check("comp_keys", kFail, fmt("key=0x%llX bkey=0x%02X (zero -> decryption broken?)",
                                         static_cast<unsigned long long>(keys.key), keys.bkey));

    const int screenW = GetSystemMetrics(SM_CXSCREEN);
    const int screenH = GetSystemMetrics(SM_CYSCREEN);

    FrameData fr;
    const bool frameOk = readFrameOnce(proc, base, keys, fr, screenW, screenH);

    // ---- entity_list pointer ----
    {
        uint64_t ptr = fr.listPtr;
        unsigned char probe[16]{};
        const bool readable = ptr >= 0x10000 && proc.readBytes(static_cast<uintptr_t>(ptr), probe, sizeof(probe));
        if (readable)
            R.check("entity_list", kOk, fmt("base+0x%llX -> 0x%llX (readable)", static_cast<unsigned long long>(offsets::ENTITY_LIST), static_cast<unsigned long long>(ptr)));
        else {
            R.check("entity_list", kFail, fmt("base+0x%llX -> 0x%llX (NOT readable)", static_cast<unsigned long long>(offsets::ENTITY_LIST), static_cast<unsigned long long>(ptr)));
            addCandidates(R, proc, base, "ENTITY_LIST", text, sigs, cands);
        }
    }

    // ---- capacity ----
    uint32_t capRaw = 0;
    const bool capRead = proc.read<uint32_t>(base + offsets::ENTITY_CAPACITY, capRaw);
    const bool capOk = capRead && isPow2(capRaw) && capRaw >= 512 && capRaw <= 16384;
    if (capOk)
        R.check("capacity", kOk, fmt("base+0x%llX = %u (power of two in 512..16384)", static_cast<unsigned long long>(offsets::ENTITY_CAPACITY), capRaw));
    else {
        R.check("capacity", kFail, fmt("base+0x%llX = %s%u (not power-of-two in 512..16384)",
                                        static_cast<unsigned long long>(offsets::ENTITY_CAPACITY), capRead ? "" : "unreadable ", capRaw));
        addCandidates(R, proc, base, "ENTITY_CAPACITY", text, sigs, cands);
    }

    // ---- entities count ----
    const int nEnts = static_cast<int>(fr.ents.size());
    if (!fr.listRead)
        R.check("entities", kFail, "entity array not readable");
    else if (nEnts >= 5 && static_cast<uint32_t>(nEnts) <= (capOk ? capRaw : fr.listCap))
        R.check("entities", kOk, fmt("%d entities (cap %u)", nEnts, capOk ? capRaw : fr.listCap));
    else
        R.check("entities", kFail, fmt("%d entities outside [5, cap=%u]%s", nEnts, capOk ? capRaw : fr.listCap,
                                        nEnts == 0 ? " (in menu / between matches?)" : ""));

    // ---- local player ----
    int camMatches = 0;
    for (const auto& e : fr.ents) {
        const float dx = e.pos.x - fr.cam.x, dz = e.pos.z - fr.cam.z;
        if (std::sqrt(dx * dx + dz * dz) < 1.0f) ++camMatches;
    }
    const Ent* local = (fr.localIdx >= 0) ? &fr.ents[static_cast<size_t>(fr.localIdx)] : nullptr;
    if (local && camMatches == 1)
        R.check("local_player", kOk, fmt("unique (idx=%d addr=0x%llX, camera-proximity matches=1)", fr.localIdx, static_cast<unsigned long long>(local->addr)));
    else if (local)
        R.check("local_player", kSus, fmt("idx=%d addr=0x%llX but camera-proximity matches=%d (expected 1)", fr.localIdx, static_cast<unsigned long long>(local->addr), camMatches));
    else {
        R.check("local_player", kFail, "local player not found (no entity near camera / no controller)");
        addCandidates(R, proc, base, "ENTITY_LIST", text, sigs, cands);
    }

    // ---- hp ----
    if (local) {
        if (local->hp >= 1.f && local->hp <= 2000.f && local->hpMax >= 1.f && local->hpMax <= 2000.f)
            R.check("hp", kOk, fmt("local hp=%.0f / %.0f (pools total; base read %.0f/%.0f)", local->hp, local->hpMax, local->hpBase, local->hpBaseMax));
        else
            R.check("hp", kFail, fmt("local hp=%.2f / %.2f out of 1..2000 (base %.2f/%.2f)", local->hp, local->hpMax, local->hpBase, local->hpBaseMax));
    } else {
        R.check("hp", kFail, "no local player -> cannot check hp");
    }

    // ---- team ----
    if (local) {
        if (local->team == 1 || local->team == 2)
            R.check("team", kOk, fmt("local team=%d (flags=0x%X)", local->team, local->flags));
        else
            R.check("team", kFail, fmt("local team=%d (flags=0x%X) not in {1,2}", local->team, local->flags));
    } else {
        R.check("team", kFail, "no local player -> cannot check team");
    }

    // ---- unique id (uidEnt) nonzero + stable ----
    if (local) {
        uint32_t u1 = 0, u2 = 0;
        proc.read<uint32_t>(local->addr + offsets::ENT_UID, u1);
        Sleep(120);
        proc.read<uint32_t>(local->addr + offsets::ENT_UID, u2);
        if (u1 != 0 && u1 == u2)
            R.check("unique_id", kOk, fmt("ent+0x138 uid=%u != 0 and stable (two reads)", u1));
        else
            R.check("unique_id", kFail, fmt("ent+0x138 uid=%u then %u (zero or unstable)", u1, u2));
    } else {
        R.check("unique_id", kFail, "no local player -> cannot check unique id");
    }

    // ---- hero id ----
    if (heroKnown(fr.heroId))
        R.check("hero_id", kOk, fmt("0x%04X (%s) found in heroes.cpp", fr.heroId, heroes::nameOf(fr.heroId).c_str()));
    else
        R.check("hero_id", kFail, fmt("0x%04X (%s) not in heroes.cpp%s", fr.heroId, heroes::nameOf(fr.heroId).c_str(),
                                       fr.heroId == 0 ? " — no local hero (in menu?)" : ""));

    // ---- position range ----
    {
        int bad = 0;
        for (const auto& e : fr.ents) {
            if (std::fabs(e.pos.x) > 20000.f || std::fabs(e.pos.y) > 20000.f || std::fabs(e.pos.z) > 20000.f) ++bad;
        }
        if (local && bad == 0)
            R.check("position", kOk, fmt("all %d entities |pos| < 20000 (local %.1f,%.1f,%.1f)", nEnts, local->pos.x, local->pos.y, local->pos.z));
        else
            R.check("position", kFail, fmt("%d entities out of |pos|<20000 (local %s)", bad, local ? "present" : "missing"));
    }

    // ---- component pointers sane (decryption without explosion) ----
    if (local) {
        const uint64_t hpC = decryptComponent(proc, local->addr, offsets::COMP_HEALTH, keys.key, keys.bkey);
        const uint64_t mvC = decryptComponent(proc, local->addr, offsets::COMP_MOVEMENT, keys.key, keys.bkey);
        const bool sane = hpC >= 0x10000 && hpC < 0x7FFFFFFFFFFFull && mvC >= 0x10000 && mvC < 0x7FFFFFFFFFFFull;
        if (sane) R.check("comp_decrypt", kOk, fmt("health=0x%llX movement=0x%llX", static_cast<unsigned long long>(hpC), static_cast<unsigned long long>(mvC)));
        else      R.check("comp_decrypt", kFail, fmt("health=0x%llX movement=0x%llX (bad pointer)", static_cast<unsigned long long>(hpC), static_cast<unsigned long long>(mvC)));
    } else {
        R.check("comp_decrypt", kFail, "no local player -> cannot check component pointers");
    }

    // ---- signature cross-check ----
    if (sigs.empty()) {
        R.check("signatures", kSus, "signatures.ini missing or empty -> run --gen-signatures");
    } else {
        for (size_t i = 0; i < sigs.size(); ++i) {
            const std::string& nm = sigs[i].name;
            const uint64_t cur = currentRva(nm);
            if (cands[i].empty()) {
                R.check(("sig:" + nm).c_str(), kFail, fmt("pattern no longer matches in .text (current offsets.hpp 0x%llX)", static_cast<unsigned long long>(cur)));
                addCandidates(R, proc, base, nm, text, sigs, cands);
                continue;
            }
            const uint64_t rva = static_cast<uint64_t>(cands[i][0].target) - base;
            if (rva == cur)
                R.check(("sig:" + nm).c_str(), kOk, fmt("target rva=0x%llX matches offsets.hpp (%zu matches)", static_cast<unsigned long long>(rva), cands[i].size()));
            else
                R.check(("sig:" + nm).c_str(), kFail, fmt("target rva=0x%llX DIFFERS from offsets.hpp 0x%llX (%zu matches)", static_cast<unsigned long long>(rva), static_cast<unsigned long long>(cur), cands[i].size()));
        }
    }

    // ---- summary ----
    R.raw("");
    R.raw(fmt("RESULT: %d OK, %d SUSPECT, %d FAIL", R.nOk, R.nSus, R.nFail));

    // ---- publish the result for the in-GUI HEALTH page ----
    {
        VerifyInfo vi;
        vi.ran = true;
        vi.ok = (R.nFail == 0);
        vi.okCount = R.nOk;
        vi.suspect = R.nSus;
        vi.fail = R.nFail;
        vi.when = GetTickCount64();
        vi.firstFail = R.firstFail;
        setLastVerifyInfo(vi);
    }

    // ---- settle the summary (what got verified / needs verification) ----
    if (R.nFail == 0) {
        std::vector<std::string> snip;
        snip.push_back("// ---- offsets.hpp (verified) — build 2.26.0.1.156318 ----");
        snip.push_back(fmt("inline constexpr uint64_t ENTITY_LIST            = 0x%llXULL;", static_cast<unsigned long long>(offsets::ENTITY_LIST)));
        snip.push_back(fmt("inline constexpr uint64_t ENTITY_CAPACITY        = 0x%llXULL;", static_cast<unsigned long long>(offsets::ENTITY_CAPACITY)));
        snip.push_back(fmt("inline constexpr uint64_t CAMERA_ENC             = 0x%llXULL;", static_cast<unsigned long long>(offsets::CAMERA_ENC)));
        snip.push_back(fmt("inline constexpr uint64_t CLIENT_GAME            = 0x%llXULL;", static_cast<unsigned long long>(offsets::CLIENT_GAME)));
        snip.push_back(fmt("inline constexpr uint64_t GKEY_PTR               = 0x%llXULL;", static_cast<unsigned long long>(offsets::GKEY_PTR)));
        snip.push_back(fmt("inline constexpr uint64_t BYTE_KEY               = 0x%llXULL;", static_cast<unsigned long long>(offsets::BYTE_KEY)));
        snip.push_back(fmt("inline constexpr uint64_t COMP_KEY_OFF           = 0x%llXULL;", static_cast<unsigned long long>(offsets::COMP_KEY_OFF)));
        R.raw("");
        R.raw("---- offsets.hpp snippet (copy-paste) ----");
        for (const auto& s : snip) R.raw(s);
        std::ofstream sf("offsets_snippet.hpp");
        if (sf.is_open()) { for (const auto& s : snip) sf << s << "\n"; }
    }

    if (!R.save(reportPath)) vout("WARN: cannot write %s\n", reportPath.c_str());
    else vout("report written: %s\n", reportPath.c_str());

    // Copy the report to the log (aimassist.log) - so it is recorded per run
    {
        std::ofstream lf("aimassist.log", std::ios::app);
        if (lf.is_open()) {
            lf << "\n===== OFFSET VERIFY REPORT =====\n";
            for (const auto& l : R.lines) lf << l << "\n";
            lf << "===== END REPORT =====\n";
            vout("report appended to aimassist.log\n");
        }
    }

    return R.nFail > 0 ? 1 : 0;
}

// ---------------------------------------------------------------------------
//  --find-offsets
// ---------------------------------------------------------------------------
int doFindOffsets() {
    Process proc;
    uintptr_t base = 0;
    std::string err;
    if (!attachGame(proc, base, err)) { vout("[FAIL] attach: %s\n", err.c_str()); return 1; }

    const auto sigs = otool::loadSignatures("signatures.ini");
    if (sigs.empty()) { vout("[FAIL] signatures.ini missing/empty (run --gen-signatures)\n"); return 1; }

    const otool::Section text = otool::peSection(proc, base, ".text");
    if (!text.ok) { vout("[FAIL] .text section not found\n"); return 1; }
    vout("base=0x%llX  .text=0x%llX size=%zu\n", static_cast<unsigned long long>(base),
                static_cast<unsigned long long>(text.start), text.size);

    int fail = 0;
    for (const auto& s : sigs) {
        const auto cands = otool::scanSig(proc, text.start, text.size, s, 64);
        vout("\n[%s] rule=%s disp_off=%d  matches=%zu\n", s.name.c_str(), s.rule.c_str(), s.dispOff, cands.size());
        if (cands.empty()) { vout("  [FAIL] no match\n"); ++fail; continue; }
        for (size_t i = 0; i < cands.size() && i < 8; ++i) {
            const auto& c = cands[i];
            vout("  match[%zu] addr=0x%llX -> target=0x%llX rva=0x%llX\n", i,
                        static_cast<unsigned long long>(c.matchAddr), static_cast<unsigned long long>(c.target),
                        static_cast<unsigned long long>(c.target - base));
        }
        const uint64_t rva = static_cast<uint64_t>(cands[0].target) - base;
        const uint64_t cur = currentRva(s.name);
        if (cur && rva == cur) vout("  [OK] matches offsets.hpp (0x%llX)\n", static_cast<unsigned long long>(cur));
        else { vout("  [FAIL] differs from offsets.hpp (0x%llX)\n", static_cast<unsigned long long>(cur)); ++fail; }
    }
    vout("\nRESULT: %s\n", fail ? "FAIL" : "OK");
    return fail ? 1 : 0;
}

// ---------------------------------------------------------------------------
//  --scan-capacity
// ---------------------------------------------------------------------------
int doScanCapacity() {
    Process proc;
    uintptr_t base = 0;
    std::string err;
    if (!attachGame(proc, base, err)) { vout("[FAIL] attach: %s\n", err.c_str()); return 1; }

    uint64_t list = 0;
    proc.read<uint64_t>(base + offsets::ENTITY_LIST, list);
    uint32_t cur = 0;
    proc.read<uint32_t>(base + offsets::ENTITY_CAPACITY, cur);
    vout("ENTITY_LIST ptr=0x%llX  current ENTITY_CAPACITY(0x%llX)=%u\n",
                static_cast<unsigned long long>(list), static_cast<unsigned long long>(offsets::ENTITY_CAPACITY), cur);

    int found = 0;
    const uintptr_t center = base + offsets::ENTITY_LIST;
    for (int64_t d = -0x400; d <= 0x400; d += 4) {
        uint32_t v = 0;
        const uintptr_t a = static_cast<uintptr_t>(static_cast<int64_t>(center) + d);
        if (!proc.read<uint32_t>(a, v)) continue;
        if (!isPow2(v) || v < 512 || v > 16384) continue;
        const uint64_t rva = a - base;
        unsigned char probe[16]{};
        const bool ok = list >= 0x10000 && proc.readBytes(static_cast<uintptr_t>(list), probe, sizeof(probe));
        vout("  candidate rva=0x%llX value=%u %s\n", static_cast<unsigned long long>(rva), v,
                    rva == offsets::ENTITY_CAPACITY ? "<-- current offset" : "");
        ++found;
    }
    if (!found) vout("  no candidate found in window\n");

    const bool curOk = isPow2(cur) && cur >= 512 && cur <= 16384;
    vout("RESULT: %s\n", curOk ? "OK" : "FAIL");
    return curOk ? 0 : 1;
}

// ---------------------------------------------------------------------------
//  --calibrate : calibrate component fields hp / team / uid
// ---------------------------------------------------------------------------
int doCalibrate() {
    Process proc;
    uintptr_t base = 0;
    std::string err;
    if (!attachGame(proc, base, err)) { vout("[FAIL] attach: %s\n", err.c_str()); return 1; }

    CompKeys keys;
    readCompKeys(proc, base, keys);
    FrameData fr;
    if (!readFrameOnce(proc, base, keys, fr, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)) || fr.localIdx < 0) {
        vout("[FAIL] cannot read frame / local player\n");
        return 1;
    }
    const Ent& local = fr.ents[static_cast<size_t>(fr.localIdx)];
    vout("local addr=0x%llX hp=%.0f/%.0f flags=0x%X uidEnt=%u hero=0x%04X\n",
                static_cast<unsigned long long>(local.addr), local.hp, local.hpMax, local.flags, local.uidEnt, fr.heroId);

    // hp: floats around OFF_HEALTH
    const uint64_t hpC = decryptComponent(proc, local.addr, offsets::COMP_HEALTH, keys.key, keys.bkey);
    if (hpC >= 0x10000) {
        vout("\n[hp] comp=0x%llX — offsets 0xD0..0x140 (step 4): float values\n", static_cast<unsigned long long>(hpC));
        for (uint64_t o = 0xD0; o <= 0x140; o += 4) {
            float f = 0.f;
            if (!proc.read<float>(hpC + o, f)) continue;
            if (f > 0.01f && f < 2000.f)
                vout("  +0x%03llX = %.2f%s\n", static_cast<unsigned long long>(o), f,
                            o == offsets::OFF_HEALTH ? "   <-- current OFF_HEALTH" : (o == offsets::OFF_HEALTH_MAX ? "   <-- current OFF_HEALTH_MAX" : ""));
        }
    } else vout("[FAIL] hp component pointer invalid\n");

    // team: u32 around OFF_TEAM_FLAGS
    const uint64_t tmC = decryptComponent(proc, local.addr, offsets::COMP_TEAM, keys.key, keys.bkey);
    if (tmC >= 0x10000) {
        vout("\n[team] comp=0x%llX — offsets 0x40..0x80 (step 4): values with (v>>23)&3 in {1,2}\n", static_cast<unsigned long long>(tmC));
        for (uint64_t o = 0x40; o <= 0x80; o += 4) {
            uint32_t v = 0;
            if (!proc.read<uint32_t>(tmC + o, v)) continue;
            const uint32_t t = (v >> 23) & 3;
            if (t == 1 || t == 2)
                vout("  +0x%03llX = 0x%08X (team=%u)%s\n", static_cast<unsigned long long>(o), v, t,
                            o == offsets::OFF_TEAM_FLAGS ? "   <-- current OFF_TEAM_FLAGS" : "");
        }
    } else vout("[FAIL] team component pointer invalid\n");

    // uid: u32 around OFF_UID
    const uint64_t lkC = decryptComponent(proc, local.addr, offsets::COMP_LINK, keys.key, keys.bkey);
    if (lkC >= 0x10000) {
        vout("\n[uid] comp=0x%llX — offsets 0xB0..0x110 (step 4): nonzero stable values\n", static_cast<unsigned long long>(lkC));
        for (uint64_t o = 0xB0; o <= 0x110; o += 4) {
            uint32_t a = 0, b = 0;
            if (!proc.read<uint32_t>(lkC + o, a)) continue;
            if (!proc.read<uint32_t>(lkC + o, b)) continue;
            if (a != 0 && a == b && a != 0xFFFFFFFFu)
                vout("  +0x%03llX = %u%s\n", static_cast<unsigned long long>(o), a,
                            o == offsets::OFF_UID ? "   <-- current OFF_UID" : "");
        }
    } else vout("[info] link component (0x33) not on this entity -> uid from ent+0x138\n");
    {
        vout("\n[uid ent+0x120..0x160] nonzero stable u32:\n");
        for (uint64_t o = 0x120; o <= 0x160; o += 4) {
            uint32_t a = 0, b = 0;
            if (!proc.read<uint32_t>(local.addr + o, a)) continue;
            if (!proc.read<uint32_t>(local.addr + o, b)) continue;
            if (a != 0 && a == b && a != 0xFFFFFFFFu)
                vout("  ent+0x%03llX = %u%s\n", static_cast<unsigned long long>(o), a,
                            o == offsets::ENT_UID ? "   <-- current ENT_UID" : "");
        }
    }

    return 0;
}

// ---------------------------------------------------------------------------
//  --dump-heroes
// ---------------------------------------------------------------------------
int doDumpHeroes() {
    int n = 0;
    const auto* infos = heroes::all(n);
    vout("heroes.cpp table: %d entries\n", n);
    for (int i = 0; i < n; ++i) vout("  0x%04X  %s\n", infos[i].id, infos[i].name);

    Process proc;
    uintptr_t base = 0;
    std::string err;
    if (!attachGame(proc, base, err)) { vout("\n[FAIL] attach: %s (table only)\n", err.c_str()); return 1; }

    CompKeys keys;
    readCompKeys(proc, base, keys);
    FrameData fr;
    if (!readFrameOnce(proc, base, keys, fr, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN))) {
        vout("\n[FAIL] cannot read frame\n");
        return 1;
    }
    vout("\nlive entities (%zu):\n", fr.ents.size());
    for (size_t i = 0; i < fr.ents.size(); ++i) {
        const auto& e = fr.ents[i];
        const uint32_t hid = (static_cast<int>(i) == fr.localIdx) ? fr.heroId : readHeroIdOf(proc, keys, e.addr);
        vout("  e%-2zu 0x%llX hero=0x%04X %-18s team=%d hp=%.0f/%.0f%s\n", i,
                    static_cast<unsigned long long>(e.addr), hid, heroes::nameOf(hid).c_str(), e.team, e.hp, e.hpMax,
                    static_cast<int>(i) == fr.localIdx ? "  <-- local" : "");
    }
    vout("local hero: 0x%04X %s\n", fr.heroId, heroes::nameOf(fr.heroId).c_str());
    return 0;
}

// ---------------------------------------------------------------------------
//  --snapshot / --diff
// ---------------------------------------------------------------------------
std::map<std::string, std::string> takeSnapshot(const Process& proc, uintptr_t base, const CompKeys& keys, const FrameData& fr) {
    std::map<std::string, std::string> m;
    m["base"] = fmt("0x%llX", static_cast<unsigned long long>(base));
    m["key"]  = fmt("0x%llX", static_cast<unsigned long long>(keys.key));
    m["bkey"] = fmt("0x%02X", keys.bkey);
    m["list"] = fmt("0x%llX", static_cast<unsigned long long>(fr.listPtr));
    m["cap"]  = fmt("%u", fr.listCap);
    m["ents"] = fmt("%zu", fr.ents.size());
    m["local_idx"] = fmt("%d", fr.localIdx);
    m["local_hero"] = fmt("0x%04X", fr.heroId);
    if (fr.localIdx >= 0) {
        const Ent& l = fr.ents[static_cast<size_t>(fr.localIdx)];
        m["local_addr"] = fmt("0x%llX", static_cast<unsigned long long>(l.addr));
        m["local_team"] = fmt("%d", l.team);
        m["local_hp"]   = fmt("%.0f", l.hp);
        m["local_hpMax"] = fmt("%.0f", l.hpMax);
    }
    for (size_t i = 0; i < fr.ents.size(); ++i) {
        const auto& e = fr.ents[i];
        const std::string p = fmt("e%zu.", i);
        m[p + "addr"] = fmt("0x%llX", static_cast<unsigned long long>(e.addr));
        m[p + "team"] = fmt("%d", e.team);
        m[p + "hp"]   = fmt("%.0f", e.hp);
        m[p + "uidEnt"] = fmt("%u", e.uidEnt);
        m[p + "hero"] = fmt("0x%04X", readHeroIdOf(proc, keys, e.addr));
        m[p + "pos"]  = fmt("%.1f,%.1f,%.1f", e.pos.x, e.pos.y, e.pos.z);
    }
    return m;
}

std::string snapshotPath(const std::string& label) { return "snapshot_" + label + ".txt"; }

int doSnapshot(const std::string& label) {
    Process proc;
    uintptr_t base = 0;
    std::string err;
    if (!attachGame(proc, base, err)) { vout("[FAIL] attach: %s\n", err.c_str()); return 1; }
    CompKeys keys;
    readCompKeys(proc, base, keys);
    FrameData fr;
    const bool ok = readFrameOnce(proc, base, keys, fr, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN));
    if (!ok || !fr.listRead) { vout("[FAIL] cannot read frame\n"); return 1; }

    const auto m = takeSnapshot(proc, base, keys, fr);
    const std::string path = snapshotPath(label);
    std::ofstream f(path);
    if (!f.is_open()) { vout("[FAIL] cannot write %s\n", path.c_str()); return 1; }
    for (const auto& kv : m) f << kv.first << "=" << kv.second << "\n";
    vout("snapshot '%s' written: %s (%zu keys, ents=%zu, local_idx=%d)\n", label.c_str(), path.c_str(), m.size(), fr.ents.size(), fr.localIdx);
    return (fr.localIdx >= 0 && fr.ents.size() >= 5) ? 0 : 1;
}

int doDiff(const std::string& label, const std::string& beforeLabel) {
    Process proc;
    uintptr_t base = 0;
    std::string err;
    if (!attachGame(proc, base, err)) { vout("[FAIL] attach: %s\n", err.c_str()); return 1; }
    CompKeys keys;
    readCompKeys(proc, base, keys);
    FrameData fr;
    if (!readFrameOnce(proc, base, keys, fr, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)) || !fr.listRead) {
        vout("[FAIL] cannot read frame\n");
        return 1;
    }
    const auto now = takeSnapshot(proc, base, keys, fr);
    const std::string bpath = snapshotPath(beforeLabel);
    std::ifstream f(bpath);
    if (!f.is_open()) { vout("[FAIL] snapshot '%s' not found (%s)\n", beforeLabel.c_str(), bpath.c_str()); return 1; }
    std::map<std::string, std::string> before;
    std::string line;
    while (std::getline(f, line)) {
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        before[line.substr(0, eq)] = line.substr(eq + 1);
    }

    int shown = 0;
    vout("diff  before=%s  after=now\n", bpath.c_str());
    for (const auto& kv : now) {
        auto it = before.find(kv.first);
        if (it == before.end()) { vout("  + %s = %s (new)\n", kv.first.c_str(), kv.second.c_str()); ++shown; continue; }
        if (it->second != kv.second) {
            if (shown < 40) vout("  ~ %s : %s -> %s\n", kv.first.c_str(), it->second.c_str(), kv.second.c_str());
            ++shown;
        }
    }
    for (const auto& kv : before) {
        if (!now.count(kv.first)) { vout("  - %s = %s (gone)\n", kv.first.c_str(), kv.second.c_str()); ++shown; }
    }
    vout("changed keys: %d\n", shown);
    const bool structOk = fr.listRead && fr.localIdx >= 0 && fr.ents.size() >= 5;
    vout("RESULT: %s\n", structOk ? "OK" : "FAIL");
    return structOk ? 0 : 1;
}

// ---------------------------------------------------------------------------
//  --autoupdate : rewrites statics in offsets.hpp with the new values (after verify)
// ---------------------------------------------------------------------------
bool patchOffsetsFile(const std::string& path, const std::vector<std::pair<std::string, uint64_t>>& changes, std::string& err) {
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) { err = "cannot open " + path; return false; }
    std::stringstream ss;
    ss << in.rdbuf();
    in.close();
    std::string text = ss.str();

    int done = 0;
    for (const auto& ch : changes) {
        const std::string& name = ch.first;
        size_t pos = 0, hit = std::string::npos;
        while ((pos = text.find(name, pos)) != std::string::npos) {
            const bool leftOk  = (pos == 0) || !(std::isalnum(static_cast<unsigned char>(text[pos - 1])) || text[pos - 1] == '_');
            const size_t after = pos + name.size();
            const bool rightOk = (after >= text.size()) || !(std::isalnum(static_cast<unsigned char>(text[after])) || text[after] == '_');
            if (leftOk && rightOk) { hit = pos; break; }
            pos = after;
        }
        if (hit == std::string::npos) { err = "name not found in offsets.hpp: " + name; return false; }
        const size_t eq = text.find('=', hit);
        if (eq == std::string::npos) { err = "no '=' for " + name; return false; }
        const size_t hx = text.find("0x", eq);
        if (hx == std::string::npos) { err = "no hex for " + name; return false; }
        size_t end = hx + 2;
        while (end < text.size() && std::isxdigit(static_cast<unsigned char>(text[end]))) ++end;
        char buf[32];
        std::snprintf(buf, sizeof(buf), "0x%llX", static_cast<unsigned long long>(ch.second));
        text.replace(hx, end - hx, buf);
        ++done;
    }

    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) { err = "cannot write " + path; return false; }
    out << text;
    return done == static_cast<int>(changes.size());
}

int doAutoUpdate() {
    Process proc;
    uintptr_t base = 0;
    std::string err;
    if (!attachGame(proc, base, err)) { vout("[FAIL] attach: %s\n", err.c_str()); return 1; }

    const auto sigs = otool::loadSignatures("signatures.ini");
    if (sigs.empty()) { vout("[FAIL] signatures.ini missing/empty\n"); return 1; }
    const otool::Section text = otool::peSection(proc, base, ".text");
    if (!text.ok) { vout("[FAIL] .text section not found\n"); return 1; }

    vout("auto-update: scanning %zu signatures ...\n", sigs.size());
    std::vector<std::pair<std::string, uint64_t>> changes;
    int fails = 0;
    for (const auto& s : sigs) {
        const uint64_t cur = currentRva(s.name);
        const auto cands = otool::scanSig(proc, text.start, text.size, s, 16);
        if (cands.empty()) {
            vout("[FAIL] %s : pattern no longer matches in .text — manual update needed\n", s.name.c_str());
            ++fails;
            continue;
        }
        uint64_t newRva = 0;
        std::string note;
        bool ok = false;
        for (const auto& c : cands) {
            const uint64_t rva = static_cast<uint64_t>(c.target) - base;
            if (validateCandidate(proc, base, s.name, rva, note)) { newRva = rva; ok = true; break; }
        }
        if (!ok) {
            vout("[FAIL] %s : %zu match(es) but none validate — manual check\n", s.name.c_str(), cands.size());
            ++fails;
            continue;
        }
        if (cur != 0 && newRva == cur) {
            vout("[OK]     %s = 0x%llX (unchanged)\n", s.name.c_str(), static_cast<unsigned long long>(cur));
        } else {
            vout("[UPDATE] %s : 0x%llX -> 0x%llX (%s)\n", s.name.c_str(),
                 static_cast<unsigned long long>(cur), static_cast<unsigned long long>(newRva), note.c_str());
            changes.push_back({ s.name, newRva });
        }
    }

    if (fails) {
        vout("\nAUTO-UPDATE: %d signature(s) failed — offsets.hpp NOT modified\n", fails);
        return 1;
    }
    if (changes.empty()) {
        vout("\nAUTO-UPDATE: nothing to change — all statics already match offsets.hpp\n");
        return 0;
    }

    std::string offPath = "..\\..\\src\\offsets.hpp";
    if (GetFileAttributesA(offPath.c_str()) == INVALID_FILE_ATTRIBUTES) offPath = "src\\offsets.hpp";
    if (GetFileAttributesA(offPath.c_str()) == INVALID_FILE_ATTRIBUTES) {
        vout("[FAIL] offsets.hpp not found (tried ..\\..\\src and src)\n");
        return 1;
    }

    CopyFileA(offPath.c_str(), (offPath + ".bak").c_str(), FALSE);
    std::string perr;
    if (!patchOffsetsFile(offPath, changes, perr)) {
        vout("[FAIL] patch offsets.hpp: %s\n", perr.c_str());
        return 1;
    }
    vout("\nAUTO-UPDATE: offsets.hpp patched (%zu changes), backup: offsets.hpp.bak\nREBUILD REQUIRED\n", changes.size());
    return 0;
}

// ---------------------------------------------------------------------------
int doGenSignatures() {
    Process proc;
    uintptr_t base = 0;
    std::string err;
    if (!attachGame(proc, base, err)) { vout("[FAIL] attach: %s\n", err.c_str()); return 1; }
    std::string log;
    const bool ok = otool::generateSignatures(proc, base, "signatures.ini", log);
    vout("%s\n%s\n", log.c_str(), ok ? "signatures.ini written" : "FAILED to write signatures.ini");
    return ok ? 0 : 1;
}

} // namespace

void verifierBeginCapture() {
    std::lock_guard<std::mutex> lk(g_outMtx);
    g_capture.clear();
    g_captureOn = true;
}

std::string verifierEndCapture() {
    std::lock_guard<std::mutex> lk(g_outMtx);
    g_captureOn = false;
    std::string s;
    s.swap(g_capture);
    return s;
}

// ---------------------------------------------------------------------------
int runOffsetsCli(int argc, wchar_t** argv) {
    auto argStr = [&](int i) -> std::string {
        if (i >= argc || !argv[i]) return {};
        const int n = WideCharToMultiByte(CP_UTF8, 0, argv[i], -1, nullptr, 0, nullptr, nullptr);
        if (n <= 0) return {};
        std::string s(static_cast<size_t>(n - 1), '\0');
        WideCharToMultiByte(CP_UTF8, 0, argv[i], -1, s.data(), n, nullptr, nullptr);
        return s;
    };

    for (int i = 1; i < argc; ++i) {
        const std::string a = argStr(i);
        if (a == "--verify")       return doVerify("offsets_report.txt");
        if (a == "--find-offsets") return doFindOffsets();
        if (a == "--scan-capacity") return doScanCapacity();
        if (a == "--calibrate")    return doCalibrate();
        if (a == "--dump-heroes")  return doDumpHeroes();
        if (a == "--gen-signatures") return doGenSignatures();
        if (a == "--autoupdate")   return doAutoUpdate();
        if (a == "--snapshot")     return doSnapshot(i + 1 < argc ? argStr(i + 1) : "before");
        if (a == "--diff")         return doDiff(i + 1 < argc ? argStr(i + 1) : "after", "before");
    }
    return -1;
}
