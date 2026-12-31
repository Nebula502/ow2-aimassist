#include "offset_tool.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>

#include "offsets.hpp"

namespace otool {
namespace {

struct ParsedPattern {
    std::vector<uint8_t> bytes;
    std::vector<uint8_t> mask; // 1 = byte must match, 0 = wildcard
    bool valid = false;
};

ParsedPattern parsePattern(const std::string& pattern) {
    ParsedPattern p;
    size_t i = 0;
    const size_t len = pattern.size();
    auto skipWs = [&]() {
        while (i < len && (pattern[i] == ' ' || pattern[i] == '\t' || pattern[i] == '\r' || pattern[i] == '\n')) ++i;
    };
    while (i < len) {
        skipWs();
        if (i >= len) break;
        if (pattern[i] == '?') {
            p.bytes.push_back(0);
            p.mask.push_back(0);
            ++i;
            if (i < len && pattern[i] == '?') ++i;
        } else {
            if (i + 1 >= len) return ParsedPattern{};
            char buf[3] = { pattern[i], pattern[i + 1], 0 };
            char* end = nullptr;
            const long v = std::strtol(buf, &end, 16);
            if (end != buf + 2) return ParsedPattern{};
            p.bytes.push_back(static_cast<uint8_t>(v));
            p.mask.push_back(1);
            i += 2;
        }
        skipWs();
    }
    p.valid = !p.bytes.empty();
    return p;
}

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
    return s.substr(a, b - a);
}

std::string toHexBytes(const uint8_t* data, const uint8_t* mask, size_t n) {
    std::string out;
    char buf[8];
    for (size_t i = 0; i < n; ++i) {
        if (mask[i]) std::snprintf(buf, sizeof(buf), "%02X", data[i]);
        else         std::snprintf(buf, sizeof(buf), "??");
        out += buf;
        if (i + 1 < n) out += ' ';
    }
    return out;
}

// Locates a PE section (e.g. .text) via the module headers
bool readRegion(const Process& proc, uintptr_t start, size_t size, std::vector<uint8_t>& out) {
    out.assign(size, 0);
    const size_t chunk = 4u * 1024u * 1024u;
    size_t done = 0;
    while (done < size) {
        const size_t n = std::min(chunk, size - done);
        if (!proc.readBytes(start + done, out.data() + done, n)) {
            // end of the mapping -> stop (bounds check)
            done += std::min<size_t>(0x1000, size - done);
            continue;
        }
        done += n;
    }
    return true;
}

} // namespace

bool ruleKnown(const std::string& rule) {
    return rule == "rip_ref" || rule == "rip_deref" || rule == "literal_qword" ||
           rule == "literal_dword" || rule == "offset_from";
}

Section peSection(const Process& proc, uintptr_t moduleBase, const char* name) {
    Section s;
    if (!moduleBase || !name) return s;

    IMAGE_DOS_HEADER dos{};
    if (!proc.read<IMAGE_DOS_HEADER>(moduleBase, dos) || dos.e_magic != 0x5A4D) return s;

    const uintptr_t nt = moduleBase + static_cast<uintptr_t>(dos.e_lfanew);
    uint32_t sig = 0;
    if (!proc.read<uint32_t>(nt, sig) || sig != 0x00004550) return s;

    IMAGE_FILE_HEADER fh{};
    if (!proc.read<IMAGE_FILE_HEADER>(nt + 4, fh)) return s;

    const uintptr_t secTable = nt + 4 + sizeof(IMAGE_FILE_HEADER) + fh.SizeOfOptionalHeader;
    for (int i = 0; i < fh.NumberOfSections; ++i) {
        IMAGE_SECTION_HEADER sh{};
        if (!proc.read<IMAGE_SECTION_HEADER>(secTable + static_cast<uintptr_t>(i) * sizeof(IMAGE_SECTION_HEADER), sh)) break;
        char nm[9] = {};
        std::memcpy(nm, sh.Name, 8);
        if (std::strcmp(nm, name) == 0) {
            s.start = moduleBase + sh.VirtualAddress;
            s.size  = sh.Misc.VirtualSize ? sh.Misc.VirtualSize : sh.SizeOfRawData;
            s.ok    = s.size > 0;
            return s;
        }
    }
    return s;
}

std::vector<Sig> loadSignatures(const std::string& path) {
    std::vector<Sig> out;
    std::ifstream f(path);
    if (!f.is_open()) return out;

    std::string line;
    Sig cur;
    bool inSig = false;
    while (std::getline(f, line)) {
        const std::string t = trim(line);
        if (t.empty() || t[0] == ';' || t[0] == '#') continue;
        if (t.front() == '[' && t.back() == ']') {
            if (inSig && !cur.name.empty() && !cur.pattern.empty()) out.push_back(cur);
            cur = Sig{};
            cur.name = trim(t.substr(1, t.size() - 2));
            inSig = !cur.name.empty();
            continue;
        }
        if (!inSig) continue;
        const size_t eq = t.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = trim(t.substr(0, eq));
        const std::string v = trim(t.substr(eq + 1));
        if      (k == "rule")     cur.rule = v;
        else if (k == "pattern")  cur.pattern = v;
        else if (k == "disp_off") cur.dispOff = std::atoi(v.c_str());
    }
    if (inSig && !cur.name.empty() && !cur.pattern.empty()) out.push_back(cur);
    return out;
}

bool saveSignatures(const std::string& path, const std::vector<Sig>& sigs) {
    std::ofstream f(path);
    if (!f.is_open()) return false;
    f << "; ow2_aimassist signatures — auto-generated (offset_tool --gen-signatures)\n";
    f << "; rule: rip_ref | rip_deref | literal_qword | literal_dword | offset_from\n";
    f << "; disp_off = byte offset of the disp32 inside the pattern (for rip_*/offset_from)\n";
    for (const auto& s : sigs) {
        f << "\n[" << s.name << "]\n";
        f << "rule = " << s.rule << "\n";
        f << "pattern = " << s.pattern << "\n";
        if (s.dispOff >= 0) f << "disp_off = " << s.dispOff << "\n";
    }
    return true;
}

std::vector<Candidate> scanSig(const Process& proc, uintptr_t textStart, size_t textSize,
                               const Sig& sig, size_t maxMatches) {
    std::vector<Candidate> out;
    const ParsedPattern p = parsePattern(sig.pattern);
    if (!p.valid || textSize == 0) return out;
    const size_t patLen = p.bytes.size();
    if (patLen > textSize) return out;

    auto pushMatch = [&](uintptr_t m) {
        Candidate c;
        c.matchAddr = m;
        if (sig.rule == "rip_ref" || sig.rule == "rip_deref" || sig.rule == "offset_from") {
            if (sig.dispOff >= 0 && static_cast<size_t>(sig.dispOff) + 4 <= patLen) {
                int32_t disp = 0;
                if (!proc.read<int32_t>(m + static_cast<uintptr_t>(sig.dispOff), disp)) { c.valid = false; out.push_back(c); return; }
                if (sig.rule == "offset_from") c.target = static_cast<uintptr_t>(static_cast<int64_t>(m) + disp);
                else c.target = static_cast<uintptr_t>(static_cast<int64_t>(m) + sig.dispOff + 4 + disp);
                if (sig.rule == "rip_deref") proc.read<uint64_t>(c.target, c.value);
            } else {
                c.valid = false;
            }
        } else {
            // literal_* : the candidate is the literal value itself
            uint64_t v = 0;
            std::memcpy(&v, p.bytes.data(), std::min<size_t>(8, patLen));
            c.target = m;
            c.value = v;
        }
        out.push_back(c);
    };

    // Read in 4KB chunks: if a page fails, unreadable pages get zeros.
    // (PAGE_GUARD / deleted pages stack up at the end).
    const size_t page = 0x1000;
    const size_t span = page + patLen;
    std::vector<uint8_t> buf(span);
    uintptr_t pos = textStart;
    const uintptr_t end = textStart + textSize;

    while (pos < end && out.size() < maxMatches) {
        const size_t rem  = static_cast<size_t>(end - pos);
        const size_t want = std::min(span, rem);
        bool got = proc.readBytes(pos, buf.data(), want);
        if (!got && want > patLen) {
            // Read the previous page too (for boundaries)
            const size_t one = std::min(page, rem);
            got = proc.readBytes(pos, buf.data(), one);
            if (!got) { pos += page; continue; }
            if (one >= patLen) {
                const size_t limit = one - patLen;
                for (size_t off = 0; off <= limit && out.size() < maxMatches; ++off) {
                    bool ok = true;
                    for (size_t j = 0; j < patLen; ++j) {
                        if (p.mask[j] && buf[off + j] != p.bytes[j]) { ok = false; break; }
                    }
                    if (ok) pushMatch(pos + off);
                }
            }
            pos += page;
            continue;
        }
        if (!got) { pos += page; continue; }

        if (want >= patLen) {
            const size_t limit = want - patLen;
            for (size_t off = 0; off <= limit && out.size() < maxMatches; ++off) {
                bool ok = true;
                for (size_t j = 0; j < patLen; ++j) {
                    if (p.mask[j] && buf[off + j] != p.bytes[j]) { ok = false; break; }
                }
                if (ok) pushMatch(pos + off);
            }
        }
        pos += page;
    }
    return out;
}

bool generateSignatures(const Process& proc, uintptr_t moduleBase, const std::string& outPath,
                        std::string& logOut) {
    logOut.clear();
    const Section text = peSection(proc, moduleBase, ".text");
    if (!text.ok) { logOut += "PE: .text section not found\n"; return false; }
    {
        char b[160];
        std::snprintf(b, sizeof(b), "text section: start=0x%llX size=%zu\n", static_cast<unsigned long long>(text.start), text.size);
        logOut += b;
    }

    std::vector<uint8_t> buf;
    readRegion(proc, text.start, text.size, buf);

    struct Target { const char* name; uint64_t rva; };
    const Target targets[] = {
        { "ENTITY_LIST",     offsets::ENTITY_LIST },
        { "ENTITY_CAPACITY", offsets::ENTITY_CAPACITY },
        { "CAMERA_ENC",      offsets::CAMERA_ENC },
        { "CLIENT_GAME",     offsets::CLIENT_GAME },
        { "GKEY_PTR",        offsets::GKEY_PTR },
        { "BYTE_KEY",        offsets::BYTE_KEY },
    };

    std::vector<Sig> sigs;
    for (const auto& t : targets) {
        const uint64_t va = moduleBase + t.rva;
        bool found = false;
        // Verify the disp32 reference: (pos + 4 + disp) == va
        for (size_t pos = 0; pos + 4 <= buf.size() && !found; ++pos) {
            int32_t disp = 0;
            std::memcpy(&disp, buf.data() + pos, 4);
            const uint64_t target = static_cast<uint64_t>(text.start + pos + 4) + static_cast<int64_t>(disp);
            if (target != va) continue;

            const size_t pre = 8;
            if (pos < pre) continue;
            const size_t start = pos - pre;
            const size_t len = pre + 4 + 12;
            if (start + len > buf.size()) continue;

            std::vector<uint8_t> b(buf.begin() + start, buf.begin() + start + len);
            std::vector<uint8_t> m(len, 1);
            for (size_t k = 0; k < 4; ++k) m[pre + k] = 0; // disp wildcard

            // The pattern must exist inside .text
            size_t hits = 0;
            for (size_t o = 0; o + len <= buf.size() && hits < 2; ++o) {
                bool ok = true;
                for (size_t j = 0; j < len; ++j) {
                    if (m[j] && buf[o + j] != b[j]) { ok = false; break; }
                }
                if (ok) ++hits;
            }
            if (hits != 1) continue;

            Sig s;
            s.name = t.name;
            s.rule = "rip_ref";
            s.pattern = toHexBytes(b.data(), m.data(), len);
            s.dispOff = static_cast<int>(pre);
            sigs.push_back(s);
            found = true;
            {
                char b[256];
                std::snprintf(b, sizeof(b), "%s: pattern start=0x%llX disp_pos=0x%llX unique\n", t.name,
                              static_cast<unsigned long long>(text.start + start),
                              static_cast<unsigned long long>(text.start + pos));
                logOut += b;
            }
        }
        if (!found) logOut += std::string(t.name) + ": NO unique rip-relative reference found\n";
    }

    return saveSignatures(outPath, sigs);
}

} // namespace otool
