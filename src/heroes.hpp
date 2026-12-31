#pragma once
#include <cstdint>
#include <string>

// =============================================================================
//  heroes.hpp — جدول أرقام الشخصيات (hero_id) → الأسماء
//  المصدر: جدول hero_id المنشور في وثائق Hypnotic (docs.hypnotic.gg/overwatch/data-types)
//          + أسماء بوتات الرينج. الرقم يُقرأ من كومبوننت الهيرو (0x82، احتياطي 0x53)
//          عند +0xD0 (u32 & 0xFFFF).
//  ملاحظة: أي رقم غير موجود بالجدول يُعرض "Hero 0xXXXX".
// =============================================================================
namespace heroes {

struct Info {
    uint32_t    id;
    const char* name;
};

// القائمة كاملة (مرتّبة حسب الرقم) — تُستخدم لعرض قائمة البروفايلات في الواجهة.
const Info* all(int& count);

// اسم الشخصية لرقم معيّن، أو "Hero 0xXXXX" إذا غير معروف.
std::string nameOf(uint32_t id);

// رقم الشخصية من الاسم (غير حساس لحالة الأحرف) — للبحث في الواجهة، يرجع 0 إذا غير موجود.
uint32_t idOf(const std::string& name);

} // namespace heroes
