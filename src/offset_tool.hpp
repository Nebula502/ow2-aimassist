#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "process.hpp"

// =============================================================================
//  offset_tool — فحص تواقيع (patterns) داخل قسم .text للوحدة (ReadProcessMemory فقط)
//  + قواعد:
//     rip_ref        : التعليمة تشير rip-relative → العنوان النهائي = match + dispOff + 4 + disp32
//     rip_deref      : مثل rip_ref ثم يقرأ qword عند العنوان النهائي (قيمة المؤشر)
//     literal_qword  : البحث عن قيمة 8 بايت حرفية (النمط = بايتات القيمة)
//     literal_dword  : البحث عن قيمة 4 بايت حرفية
//     offset_from    : العنوان النهائي = match + disp32 (إزاحة نسبية من بداية المطابقة)
// =============================================================================
namespace otool {

struct Section {
    uintptr_t start = 0;
    size_t    size  = 0;
    bool      ok    = false;
};

// قراءة ترويسات PE من ذاكرة العملية (RPM) لتحديد نطاق قسم مثل ".text"
Section peSection(const Process& proc, uintptr_t moduleBase, const char* name);

struct Sig {
    std::string name;       // اسم الأوفست (مثل ENTITY_LIST)
    std::string rule;       // rip_ref | rip_deref | literal_qword | literal_dword | offset_from
    std::string pattern;    // hex مع ?? (wildcards)
    int         dispOff = -1; // موقع disp32 داخل النمط (بايت)
};

std::vector<Sig> loadSignatures(const std::string& path);
bool saveSignatures(const std::string& path, const std::vector<Sig>& sigs);

struct Candidate {
    uintptr_t matchAddr = 0; // عنوان بداية المطابقة (VA)
    uintptr_t target    = 0; // العنوان النهائي المرشح
    uint64_t  value     = 0; // قيمة مقروءة (rip_deref / literal)
    bool      valid     = true;
};

// كل المطابقات لنمط داخل [textStart, textStart+textSize)
std::vector<Candidate> scanSig(const Process& proc, uintptr_t textStart, size_t textSize,
                               const Sig& sig, size_t maxMatches = 64);

// توليد signatures.ini من البناء الحالي (يبحث عن مراجع rip-relative لعناوين الأوفستات المعروفة)
bool generateSignatures(const Process& proc, uintptr_t moduleBase, const std::string& outPath,
                        std::string& logOut);

// اسم قاعدة rip_ref/... صالح؟
bool ruleKnown(const std::string& rule);

} // namespace otool
