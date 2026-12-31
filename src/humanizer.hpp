#pragma once
#include <cstdint>
#include <random>

// -----------------------------------------------------------------------------
//  Humanizer — يتولى إضافة العشوائية والتنعيم لحركة الماوس حتى تبدو بشرية.
//  كل الدوال thread-safe? لا — تُستخدم من حلقة واحدة فقط (main thread).
// -----------------------------------------------------------------------------
class Humanizer {
public:
    explicit Humanizer(uint32_t seed);

    float uniform(float lo, float hi);          // عدد عشوائي [lo, hi)
    int   uniformInt(int lo, int hi);           // عدد صحيح [lo, hi]

    // انحراف غاوسي (jitter) بالبكسل، مقطوع عند ±3*sigma
    int   jitterPixels(float sigma);

    // نسبة الخطأ المتبقي التي تُصحَّح في هذا الإطار.
    // baseFraction هو smooth_factor من الإعدادات (0.05 = ناعم جداً جداً).
    // النتيجة = baseFraction * random(0.75, 1.25)  مقيدة بـ [0.01, 0.95]
    float stepFraction(float baseFraction);

    // ضجيج زاوي صغير (درجات) يُضاف للهدف النهائي — 0 = معطل
    float angleNoise(float sigmaDeg);

private:
    std::mt19937 rng_;
};
