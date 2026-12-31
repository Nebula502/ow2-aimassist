# ⚠️ ملاحظة اختبارية — فحص الجدران (Wall check) + Angle mode

آخر تحديث: 2026-12-31 00:04 · Build: `build\Release\ow2_aimassist.exe` (305,152 بايت)

---

## 1) Angle mode — النتيجة (تم التحقق من الكود واللوج)

| البند | النتيجة |
|---|---|
| التنفيذ في `aim_loop.cpp` (السطور ~237–247) | ✅ **مربوط فعلياً الآن** (كان السطر `if (cfg.angleMode)` محذوفاً/غير ظاهر في نسخة سابقة). الإعداد السابق `frac = humanizer.stepFraction(cfg.smoothFactor)` ثم: |
| الصيغة | `focal = fr.focalPx` (من مصفوفة الإسقاط `proj.m[5] * screenH/2`) → `yawDeg = atan2(dx, focal)` · `pitchDeg = atan2(dy, focal)` → `mvx = yawDeg * frac * cfg.angleScale` |
| الدليل من اللوج (16:07:07) | `angle aim: dx=-6.9 dy=42.9 focal=1583px -> counts=(-1,2)` — يعمل داخل اللعبة مع `hero 0x000A` (Widowmaker) و`angle_mode = 1` في `profiles.ini` |
| إعداداتك الحالية | `config.ini`: `angle_mode = 0` · `angle_scale = 5` · `profiles.ini`: Widowmaker (`0x000A`) و Ashe (`0x0200`) عليهما `angle_mode = 1` |

**ملاحظة على معنى `angle_scale`:** القيمة 5.0 تعني "5 عدّات ماوس لكل درجة" (الافتراضي في `config.hpp` = 5.0). للضبط: عدّل **Mouse scale** في TUNING أثناء تفعيل Angle mode — يتحوّل المنزلق تلقائياً لضبط `angle_scale` (المدى 0.5–30.0).
- `angle_scale` الحالي 5.0 يُنتج حركة كبيرة نسبياً (مثال اللوج: 43px خطأ ≈ 1.55° ≈ 7.7 عدّات → خرج فعلي 2). إن رأيت التصويب "يقفز" خفّضه، وإن كان "يسبح" ارفعه.
- **حدّ آمن:** `maxStepPixels` (`max_step_pixels = 3.0`) يُطبَّق على الناتج في الوضعين، فلا قفزات أكبر من 3px/إطار.

---

## 2) مشكلة "التصويب خلف الجدران" (Wall check) — ما تم إضافته

### السبب
القراءة تعتمد على `worldToScreen` فقط (`frame.cpp`) — لا يوجد أي فحص رؤية في الذاكرة أو رسوميات، فالهدف المحجوب خلف جدار له إحداثيات شاشة صالحة (يتقاطع مع FOV) فيُختار.

### الحل المُنفّذ (خارجي 100%، بدون حَقن)
1. `frame.hpp`: أُضيف لكل كيان `rayProbe` (منتصف ارتفاع الرأس `HEAD_HEIGHT * 0.5f`) + `screenRay` + `screenRayValid` + `occluded`.
2. `frame.cpp`: إسقاط نقطة الفحص على الشاشة (نفس `view*proj`) بعد تحديد اللاعب المحلي.
3. `aim_loop.cpp` (قبل اختيار الهدف، فقط إذا `cfg.visibility != 0`):
   - يتحقق أن **اللعبة في المقدمة** (`GetForegroundWindow` → PID = `proc.pid()`) — وإلا يُتخطّى الفحص (الجميع ظاهرون، سلوك آمن).
   - لكل عدو محتمل داخل FOV: يقرأ 5 بكسلات بـ `GetPixel` حول نقطة `screenRay`:
     **أفقياً** (±4px) و**عمودياً** (±10px) + نقطة الوسط للسطوع.
   - إذا كان التباين في **الاتجاهين** صغيراً (< 9) وسطوع النقطة ليس سماء/أسود (`60 < lum < 520`) → `e.occluded = true` ويُستبعد من اختيار الهدف.
4. إعداد جديد **`visibility`** (افتراضي `1` = مفعّل) في `config.hpp/cpp` و `profiles.cpp` (لكل هيرو) + **مفتاح جديد "Wall check"** في الـ GUI (بجانب FOV circle و Angle mode) + لوج `wall check ON/OFF (gui)`.
5. `config.ini` الجذر: أُضيف تعليق وشرح `visibility = 1`.

### إذا لم يعمل الفحص أو أخطأ في حالات نادرة
- **أوقف "Wall check" من الواجهة** (أو `visibility = 0` في `config.ini`) — يرجع السلوك القديم فوراً.
- يحتاج اللعبة **fullscreen** (ليس Windowed/Borderless) لأن الفحص يعتمد على بكسلات الشاشة الفعلية.
- يقيّم فقط الأهداف **داخل FOV** (لما `aimKey` مضغوط) ولا يمسّ بقية المنطق.
- التكلفة: 5 نداءات `GetPixel` لكل عدو محتمل في FOV — مع ~19 كياناً وFOV 3° عملياً 0–3 أعداء → لا تأثير يُذكر على الـ Hz.

### ملاحظة قياس مهمة (من اللوج)
في لوج 16:09:01 كان اللاعب المحلي على بُعد 14.85m عن أحد الأعداء → سمك جسم الهدف على الشاشة ≈ 14px أفقي / 7px عمودي. لذلك **النسخة الأولى (3 نقاط أفقية فقط ±4px) كانت ستعتبر الهدف "جداراً" خطأً** — عولجت بإضافة الفحص العمودي (±10px) والشرط "مسطّح في الاتجاهين معاً".

---

## 3) ملاحظة عن اختبار Kiriko (شاشة 34_kiriko.png)
أثناء الاختبار الأخير: البحث "kir" → Enter **اختر Kiriko فعلاً** (ظهر "Kiriko 0x0231" + "editing · Kiriko" في اللقطة)، لكن **`profiles.ini` الحالي لا يحتوي `[hero_0x0231]`** — لأن التغيير لم يُحفظ (الحفظ المؤجّل 400ms لم يُنفَّذ قبل الإغلاق في تلك الجلسة، أو أن `profiles.ini` الحالي هو نسخة المستخدم قبل الاختبار). ما زال موجوداً: `[hero_0x0003] [hero_0x000A] [hero_0x0042] [hero_0x006E] [hero_0x0200] [hero_0x04D8]` كما كانت. **يحتاج تأكيدك إذا تريد إبقاء بروفايل Kiriko.**

## 4) ما تم التحقق منه / لم يُتحقق

| الاختبار | النتيجة |
|---|---|
| بناء Release نظيف (`--clean-first` + حذف كل `.obj`) | ✅ 0 أخطاء · `gui.cpp` 0 تحذيرات |
| تشغيل الواجهة + لقطة JINX و AKALI مع مفتاح Wall check | ✅ `scans\ui_redesign\30_wallcheck_on.png` · `31_wallcheck_akali.png` · `32_final_build.png` |
| تبديل Wall check ON→OFF→ON + حفظ تلقائي + لوج | ✅ `config.ini visibility = 1` · لوج `wall check OFF/ON (gui)` |
| بحث البروفايل "kir" → Kiriko + تحميل بروفايلها | ✅ `34_kiriko.png` |
| استدعاء الملف من جديد بعد إعداده لبرنامج قديم (تحديث التسلسل) | كان سبب تعليق اختباري (ترتيب عمليات الملفات) — لا علاقة له بالكود |
| **فحص الجدران فعلياً داخل اللعبة (هدف خلف جدار)** | ⚠️ **needs verification** — يحتاج ماتش/رينج مع Overwatch.exe شغال؛ لا يمكن التحقق الآن (اللعبة لم تكن تعمل) |
| **Angle mode داخل اللعبة بعد التعديلات** | ✅ موجود في لوج 16:07 (قبل تعديلات اليوم) — لم يُعَد اختباره بعد آخر بناء |
| دقة عتبات `GetPixel` (9 / 60 / 520) على خرائط مختلفة | ⚠️ need verification — إن استبعد أهدافاً ظاهرة خفّض العتبة الأفقية/العمودية أو أوقف المفتاح |

---

## 5) الملفات المعدّلة اليوم
- `src/frame.hpp` · `src/frame.cpp` — حقول `rayProbe / screenRay / screenRayValid / occluded` + الإسقاط.
- `src/aim_loop.cpp` — بلوك فحص الرؤية + شرط استبعاد `occluded` + `entsMut`.
- `src/config.hpp` · `src/config.cpp` — `visibility` (load/save/clamp).
- `src/profiles.cpp` — حفظ/تطبيق `visibility` لكل هيرو.
- `src/gui.cpp` — مفتاح "Wall check" (3 مفاتيح بالصف) + layout `rcTg_[3]` + `H_TG_VIS`.
- `config.ini` (الجذر) — شرح `visibility`.
- نسخ احتياطية: `backup_ui_v3\*_before_wallcheck.*` · `gui_before_visibility.cpp` · `config.before_visibility_test.ini`.
