#pragma once
#include <cstdint>
#include <string>

struct Config {
    // --- اختيار الهدف ---
    float fovDegrees         = 2.0f;   // نصف قطر FOV حول مركز الشاشة (درجات)
    float gameFovDegrees     = 70.0f;  // needs verification — FOV اللعبة الرأسي
    int   targetMode         = 0;      // 0 = الأقرب للمركز | 1 = الأقرب مسافة | 2 = أقل صحة
    float maxAimDistance     = 200.f;  // needs verification — وحدات اللعبة

    // --- التنعيم / الميكنة البشرية ---
    float smoothFactor       = 0.07f;  // 0..1 نسبة التصحيح لكل إطار (0.07 = ناعم جداً)
    float maxStepPixels      = 4.0f;   // أقصى حركة بالبكسل لكل إطار
    float jitterSigma        = 0.7f;   // انحراف عشوائي بالبكسل
    float aimNoiseDeg        = 0.10f;  // ضجيج زاوي (درجات) — 0 = معطل
    int   delayMinMs         = 1;      // تأخير إضافي عشوائي بين الإطارات
    int   delayMaxMs         = 4;

    // --- المفاتيح (virtual-key codes) ---
    int   aimKey             = 0x05;   // VK_XBUTTON1
    int   panicKey           = 0x76;   // VK_F7
    int   toggleKey          = 0x77;   // VK_F8
    int   reloadKey          = 0x78;   // VK_F9
    int   overlayKey         = 0x75;   // VK_F6 — إظهار/إخفاء دائرة الـ FOV

    // --- متفرقات ---
    int   pollHz             = 200;
    bool  overlay            = true;
    bool  angleMode          = false;  // false = بكسل (مستحسن) | true = زاوية
    float angleScale         = 5.0f;   // angle mode: عدّادات ماوس لكل درجة
    float pixelToMouseScale  = 0.35f;  // needs verification — بكسل شاشة -> عدّاد ماوس
    bool  verbose            = false;
    int   guiStyle           = 0;      // ثيم الواجهة: 0 = JINX · 1 = AKALI
    bool  visibility         = true;   // فحص الرؤية (GetPixel): تجاهل الأهداف خلف الجدران

    bool load(const std::string& path);
    bool save(const std::string& path) const;

    // تطبيق مفتاح/قيمة واحدة (نفس أسماء مفاتيح config.ini) — ترجع true إذا عُرف المفتاح.
    bool setKey(const std::string& key, const std::string& val);
    // كتابة كل الحقول بصيغة config.ini إلى تيار.
    void writeAll(std::ostream& out) const;
    // تقييد القيم لمدى آمن (تُستدعى بعد التحميل).
    void clampValues();
};
