# Project OW AIM ASSIST

> **External · Read-only · C++17 (x64 Windows)** — أداة تصويب مساعدة (Aim Assist) لِـ Overwatch 2.
> تقرأ ذاكرة اللعبة عبر `ReadProcessMemory` فقط: **بدون حقن DLL، بدون درايفر كيرنل، بدون كتابة** على اللعبة.

![UI — AKALI](docs/screenshots/ui_akali_wallcheck.png)

---

## ⚠️ تنويه
- هذا المشروع مُعدّ **للتعلم والبحث** في هندسة الذاكرة والواجهات.
- استخدام أدوات مساعدة في Overwatch 2 قد يخالف **شروط الاستخدام (ToS)** وقد يؤدي إلى حظر الحساب — أنت المسؤول عن استخدامك.
- الأوفستات في `src/offsets.hpp` صالحة **للبناء 2.26.0.1.156318 فقط**؛ أي باتش جديد يكسرها (استخدم أداة `ow2_offsets` بعد كل باتش).

---

## ✨ الميزات

| الميزة | تفصيل |
|---|---|
| **قراءة خارجية فقط** | `PROCESS_VM_READ` + `ReadProcessMemory` — لا `WriteProcessMemory` ولا `CreateRemoteThread` |
| **أوفستات حقيقية** | statics + component IDs + crypto constants للبناء 2.26.0.1.156318 |
| **AUTO UPDATE** | أداة `ow2_offsets --find-offsets` تفحص 6 تواقيع وتحافظ على أوفستات الـ statics |
| **Verifier** | `ow2_offsets --verify` — 17 فحص (OK / SUSPECT / FAIL) + تقرير `offsets_report.txt` |
| **GUI مخصّص** | واجهة GDI+ كاملة (بدون مكتبات واجهة): ثيمان **JINX** و **AKALI**، دعم DPI، حواف مشطوفة/زخارف |
| **بروفايل لكل شخصية** | 66+ هيرو في `heroes.cpp` — ضبط منفصل لكل شخصية في `profiles.ini` + تتبّع تلقائي للهيرو داخل اللعبة |
| **Wall check** | فحص رؤية (GetPixel) لتجاهل الأهداف خلف الجدران — مفتاح في الواجهة + `visibility` في config |
| **Angle mode** | تصويب بوضع الزاوية: `atan2(Δpx, focal) × angle_scale` بدل بكسل×معامل |
| **تنعيم بشري** | smoothFactor + jitter غاوسي + ضجيج زاوي + مهل عشوائية + سقف `max_step_pixels` |
| **Overlay دائرة FOV** | نافذة شفافة click-through (GDI) — اختيارية (F6) |
| **أمان كان خيط** | watchdog يكتب stacks لأي خيط متجمّد + لوج مُدوَّر |

---

## 🖥️ الواجهة
- `docs/screenshots/` — لقطات الثيمين (JINX / AKALI).
- التفاصيل الكاملة لنظام التصميم: [`UI_GUIDE_AR.md`](UI_GUIDE_AR.md)
- ملاحظات Wall check / Angle mode: [`WALL_CHECK_NOTES_AR.md`](WALL_CHECK_NOTES_AR.md)

---

## 📁 الملفات

```
ow2-aimassist/
├── CMakeLists.txt
├── config.example.ini        # إعدادات نموذجية (انسخها إلى config.ini)
├── README.md
├── LICENSE
├── UI_GUIDE_AR.md            # دليل الواجهة ونظام التصميم
├── UPDATE_GUIDE_AR.md        # ماذا تفعل بعد تحديث اللعبة
├── SELF_UPDATE_GUIDE_AR.md   # كيف تُحدّث الأوفستات بنفسك
├── WALL_CHECK_NOTES_AR.md    # ملاحظات فحص الجدران و Angle mode
├── release/                  # ملفات جاهزة للتشغيل (exe + signatures + update.bat)
├── docs/screenshots/
└── src/
    ├── main.cpp              # نقطة الدخول + توجيه الأوامر
    ├── aim_loop.cpp/.hpp     # حلقة التصويب (اختيار هدف · wall check · angle/pixel · تنعيم)
    ├── frame.cpp/.hpp        # قراءة الإطار (view matrix · entities · local · heroId)
    ├── offsets.hpp           # كل الأوفستات + ثوابت فك التشفير (2.26.0.1.156318)
    ├── offset_tool.cpp/.hpp  # pattern scanner
    ├── verifier.cpp/.hpp     # جدول 17 فحص
    ├── verifier_gui.cpp/.hpp # واجهة ow2_offsets
    ├── offsets_cli_main.cpp  # CLI + GUI لأداة الأوفستات
    ├── gui.cpp/.hpp          # واجهة التحكم (GDI+ · JINX/AKALI)
    ├── overlay.cpp/.hpp      # دائرة FOV
    ├── input.cpp/.hpp        # SendInput (+ Arduino HID اختياري)
    ├── aim_math.cpp/.hpp · humanizer.cpp/.hpp
    ├── config.cpp/.hpp · profiles.cpp/.hpp · runtime.hpp
    ├── heroes.cpp/.hpp       # جدول hero_id → الاسم
    ├── process.cpp/.hpp · pattern_scan.cpp/.hpp
    ├── logger.cpp/.hpp · watchdog.cpp/.hpp
    └── peek.cpp              # أداة مساعدة (عرض ذاكرة حول عنوان)
```

---

## 🔨 البناء

المتطلبات: **Visual Studio 2022/2026 (MSVC x64)** + **CMake ≥ 3.20** + Windows SDK.

```bat
cmake -S . -B build -G "Visual Studio 18 2026" -A x64
cmake --build build --config Release
```
الناتج: `build\Release\ow2_aimassist.exe` · `ow2_offsets.exe` · `ow2_peek.exe`

> ⚠️ لتبني `ow2_aimassist` بعد تعديل الواجهة استخدم `--clean-first` عند وجود تغييرات في `gui.hpp` (أو احذف `build\ow2_aimassist.dir\Release\*.obj`). و`--clean-first` للثاني يمسح الأول — ابنِ الهدفين معاً: `cmake --build build --config Release`.

---

## ▶️ التشغيل

**شغّل كمسؤول (Administrator)** — بدونه لا تعمل المفاتيح ولا `SendInput` بينما اللعبة في المقدمة.

```
ow2_aimassist.exe                 :: واجهة التحكم + حلقة التصويب
ow2_aimassist.exe --nogui         :: بدون واجهة
ow2_aimassist.exe --debug         :: طباعة القيم المقروءة
ow2_aimassist.exe --config my.ini
ow2_aimassist.exe --verify        :: 17 فحص للأوفستات (exit≠0 عند أي FAIL)
ow2_aimassist.exe --find-offsets  :: AUTO UPDATE للـ statics
ow2_aimassist.exe --dump-heroes   :: طباعة جدول الشخصيات
ow2_aimassist.exe --snapshot before / --diff before
ow2_offsets.exe                   :: واجهة أداة الأوفستات
```

### المفاتيح الافتراضية
| المفتاح | الوظيفة |
|---|---|
| `X2` (زر الماوس الجانبي) | Hold = تصويب (`aim_key = 6`) |
| `F6` | إظهار/إخفاء دائرة الـ FOV |
| `F7` | خروج فوري |
| `F8` | تشغيل/إيقاف التصويب |
| `F9` | إعادة تحميل الإعدادات |
| `INSERT` | إظهار/إخفاء نافذة الواجهة |

### إعدادات مهمة في `config.ini`
| المفتاح | المعنى | الافتراضي |
|---|---|---|
| `fov_degrees` | نصف قطر FOV حول مركز الشاشة (درجات) | 2.0 |
| `smooth_factor` | نسبة التصحيح لكل إطار (أقل = أنعم) | 0.07 |
| `max_step_pixels` | أقصى حركة بالبكسل لكل إطار | 4.0 |
| `jitter_sigma` | اهتزاز غاوسي (بكسل) | 0.7 |
| `pixel_to_mouse_scale` | بكسل شاشة → عدّات ماوس (Pixel mode) | 0.35 |
| `angle_mode` | 0 = بكسل · 1 = زاوية | 0 |
| `angle_scale` | عدّات ماوس لكل درجة (Angle mode) | 5.0 |
| `visibility` | فحص الجدران (GetPixel) — 1 مفعل · 0 إيقاف | 1 |
| `poll_hz` | تردد الحلقة | 200 |
| `overlay` | دائرة الـ FOV | 1 |
| `gui_style` | الثيم: 0 = JINX · 1 = AKALI | 0 |

---

## 🗂️ بعد كل باتش للعبة
1. شغّل `ow2_offsets.exe` (أو `ow2_aimassist.exe --verify`) داخل ماتش.
2. إن ظهر FAIL → `ow2_offsets --find-offsets` (AUTO UPDATE يعيد كتابة الـ statics في `offsets.hpp` مع نسخة `.bak`).
3. الباقي (component IDs / crypto constants) يحتاج قيماً جديدة من صفحة تتبّع اللعبة — راجع [`SELF_UPDATE_GUIDE_AR.md`](SELF_UPDATE_GUIDE_AR.md).
4. دليل مختصر: [`UPDATE_GUIDE_AR.md`](UPDATE_GUIDE_AR.md).

---

## 🛡️ تقليل البصمة (ما هو مطبّق فعلياً)
- External فقط · handle قراءة فقط · لا injection ولا driver
- إدخال `SendInput` نسبي بخطوات صغيرة + jitter + توقيت متغير
- FOV صغير افتراضياً · بلا snap (تصحيح تدريجي)
- `F7` panic key

**ما يبقى قابلاً للكشف تقنياً:** أي عملية تفتح `Overwatch.exe` بصلاحية قراءة، والنوافذ الإضافية فوق اللعبة (overlay)، والأنماط الإحصائية للدقة/الاستجابة.

---

## 🤝 المساهمة
- PRs مرحّب بها (إصلاحات، أوفستات للباتشات الجديدة، تحسينات واجهة).
- لإضافة شخصية جديدة: سطر واحد في `src/heroes.cpp`.
- لا تُرسل `config.ini` / `profiles.ini` خاصة بك ولا `build/` (مغطّاة في `.gitignore`).

---

## 📄 الترخيص
[MIT](LICENSE)
