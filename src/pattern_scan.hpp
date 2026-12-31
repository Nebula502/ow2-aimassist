#pragma once
#include "process.hpp"

#include <cstdint>
#include <optional>
#include <string>

namespace pattern {

// يبحث عن نمط نصي مثل "48 8B 05 ?? ?? ?? ?? 48 89 ?? E8"
// داخل [base, base + size). يرجع أول عنوان مطابق.
// ملاحظة: ?? تعني "أي بايت" (wildcard).
std::optional<uintptr_t> scanRange(const Process& proc, uintptr_t base, size_t size, const char* pattern);

// نفس الشيء لكن على وحدة كاملة (يحصل على القاعدة والحجم تلقائياً).
std::optional<uintptr_t> scanModule(const Process& proc, const std::wstring& module, const char* pattern);

// يأخذ نتيجة scanModule لعنوان يشير إلى تعليمة rip-relative
// (مثل 48 8B 05 xx xx xx xx) ويحسب العنوان النهائي الذي تشير إليه.
// dispOffset = مكان الـ disp32 داخل النمط، dispSize = 4 عادةً.
std::optional<uintptr_t> resolveRipRelative(const Process& proc, uintptr_t instructionAddr,
                                            int dispOffset, int dispSize);

} // namespace pattern
