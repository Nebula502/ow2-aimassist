#pragma once
#include <cmath>

struct Vec2 { float x = 0.f, y = 0.f; };
struct Vec3 { float x = 0.f, y = 0.f, z = 0.f; };
struct Mat4 { float m[16]{}; };

// زاوية التصويب: pitch (فوق/تحت) و yaw (يمين/يسار) بالدرجات
struct Angle { float pitch = 0.f, yaw = 0.f; };

namespace math {

constexpr float kPi      = 3.14159265358979323846f;
constexpr float kDeg2Rad = kPi / 180.f;
constexpr float kRad2Deg = 180.f / kPi;

// يحوّل موقعاً في العالم إلى إحداثيات شاشة.
// rowVector = true  -> المصفوفة بصيغة row-vector (الإزاحة في العمود الأخير)
// rowVector = false -> صيغة column-vector (الإزاحة في الصف الأخير)
// يرجع {-1,-1} إذا كان الهدف خلف الكاميرا (w <= 0).
Vec2 worldToScreen(const Vec3& world, const Mat4& view, int screenW, int screenH, bool rowVector);

// الزاوية من نقطة إلى نقطة (pitch/yaw بالدرجات).
// ملاحظة: إشارة pitch تعتمد على محاور اللعبة — (needs verification) عبر وضع verbose.
Angle angleTo(const Vec3& from, const Vec3& to);

float normalizeYaw(float yaw);       // يرجع الزاوية في [-180, 180]
float wrapDelta(float delta);        // يلف الفرق الزاوي إلى [-180, 180]
float dist3(const Vec3& a, const Vec3& b);
float dist2(const Vec2& a, const Vec2& b);

} // namespace math
