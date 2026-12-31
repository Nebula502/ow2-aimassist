# دليل تحديث الأوفستات — ow2-aimassist (بعد أي باتش للعبة)

> الفكرة: كل سطر في تقرير `--verify` = فحص. إذا كلها `[OK]` و`RESULT: … 0 FAIL` → الأوفستات سليمة.
> إذا فيه `[FAIL]` → دوّر على **أول FAIL** واستخدم الجدول تحت.

---

## 0) شروط قبل أي فحص
1. اللعبة **شغّالة وداخل ماتش** (مو على القائمة — على القائمة `entities 0` و`hero_id 0x0000` طبيعية).
2. شغّل الأداة **كمسؤول** (Run as administrator).
3. كل الملفات في: `ow2-aimassist\build\Release\`

---

## 1) الطريقة السريعة (الأولى دائماً)
- دبل كلك على: `build\Release\update.bat`
- يشتغل لحاله: يفحص التواقيع → يعدّل `offsets.hpp` إذا لزم → يعيد البناء → يعمل `--verify` → يعرض النتيجة.
- شوف آخر سطر:
  - `RESULT: 17 OK, 0 SUSPECT, 0 FAIL` → **خلص، كل شي تمام**.
  - `RESULT: … FAIL` → كمّل على الخطوة 2.

> نفس الشي من الواجهة: افتح `ow2_offsets.exe` → زر **AUTO UPDATE**.

---

## 2) إذا فشل — وين أشوف السبب؟
افتح `build\Release\offsets_report.txt` (أو `update_log.txt`) ودوّر على أول سطر فيه `[FAIL]`.

| سطر الفحص | معناه | إذا طلع FAIL — السبب والحل |
|---|---|---|
| `attach` | الأداة ما قدرت تفتح اللعبة | شغّل كمسؤول، وتأكد أن اللعبة شغالة |
| `comp_keys` | مفاتيح فك تشفير الكومبوننتس | غالباً `GKEY_PTR`/`BYTE_KEY`/`COMP_KEY_OFF` تغيّرت → `update.bat`. لو بقي FAIL → ثوابت فك التشفير نفسها تغيّرت → **أرسل لي التقرير** |
| `entity_list` | مؤشر قائمة الكيانات مقروء | `ENTITY_LIST` تغيّر → `update.bat` يعطيك `cand: ENTITY_LIST = 0x…` → عدّلها يدوي (خطوة 4) |
| `capacity` | السعة قوة 2 بين 512 و16384 | `ENTITY_CAPACITY` تغيّر → شغّل `ow2_offsets.exe --scan-capacity` → خذ `candidate rva=0x…` اللي قيمته قوة 2 → عدّلها يدوي |
| `entities` | عدد الكيانات 5..السعة | أول شي: تأكد إنك **داخل ماتش**. لو داخل ماتش وطلعت 0 → مشكلة كومبوننتس/قائمة → أرسل لي التقرير |
| `local_player` | لاعبك موجود وواحد فقط | لو داخل ماتش وطلعت "not found" أو "matches=2+" → `OFF_POS` أو كومبوننت الحركة تغيّر → أرسل لي التقرير |
| `hp` | صحتك 1..2000 | `OFF_HEALTH`/`OFF_HEALTH_MAX`/البرك تغيّرت → شغّل `ow2_offsets.exe --calibrate` → شوف أي إزاحة تعطي قيمتك → عدّلها |
| `team` | فريقك 1 أو 2 | `OFF_TEAM_FLAGS` تغيّر → `--calibrate` → خذ الإزاحة اللي `(v>>23)&3` يعطي 1 أو 2 → عدّلها (ملاحظة: بين الجولات تطلع قيم غريبة مثل team=75 وهذا طبيعي مؤقتاً) |
| `unique_id` | المعرّف ≠ 0 وثابت | `ENT_UID` تغيّر → `--calibrate` → سطر `[uid ent+0x120..0x160]` → خذ الإزاحة الثابتة ≠ 0 |
| `hero_id` | رقم شخصيتك موجود في `heroes.cpp` | لو شخصية جديدة نزلت → أضف سطر لها في `heroes.cpp` (الرقم يظهر في نفس السطر). لو الرقم غريب/0 داخل ماتش → كومبوننت الهيرو تغيّر → أرسل لي |
| `position` | كل المواقع |<20000 | `OFF_POS` تغيّر → أرسل لي التقرير |
| `comp_decrypt` | مؤشرات الكومبوننتس سليمة | ثوابت فك التشفير (`COMP_C1/C2/C3`, الدورانات) تغيّرت → **أرسل لي التقرير** (هذي تحتاج أرقام جديدة من UC) |
| `sig:NAME` | التوقيع يطابق `offsets.hpp` | - `DIFFERS from offsets.hpp 0xOLD` + سطر `cand: NAME = 0xNEW …` → **انسخ 0xNEW** في `offsets.hpp` عند نفس الاسم (خطوة 4) <br> - `pattern no longer matches` → التوقيع نفسه قديم → بعد ما تصلح الأوفستات شغّل `ow2_offsets.exe --gen-signatures` (يعيد توليد `signatures.ini`) |

---

## 3) أوامر CLI السريعة (من داخل `build\Release` — كمسؤول)
```
ow2_offsets.exe --verify          فحص شامل → offsets_report.txt
ow2_offsets.exe --autoupdate      يعدّل statics في offsets.hpp تلقائياً (بدون بناء)
ow2_offsets.exe --find-offsets    يطبع كل مطابقات signatures.ini + rva
ow2_offsets.exe --scan-capacity   يقترح ENTITY_CAPACITY
ow2_offsets.exe --calibrate       يقترح إزاحات hp/team/uid
ow2_offsets.exe --dump-heroes     جدول الشخصيات + الهويات الحية
ow2_offsets.exe --gen-signatures  يعيد توليد signatures.ini
```

---

## 4) تعديل يدوي لـ offsets.hpp (خطوة بخطوة)
1. افتح: `ow2-aimassist\src\offsets.hpp` بـ Notepad.
2. دوّر على الاسم (مثلاً `ENTITY_LIST`) — السطر شكله:
   `inline constexpr uint64_t ENTITY_LIST            = 0x3B85A38;`
3. بدّل الرقم اللي بعد `=` بالرقم الجديد (مثلاً `0x3D12345`) — **بدون** لمس أي شي ثاني.
4. احفظ (Ctrl+S).
5. ارجع وشغّل `update.bat` (يعيد البناء + يفحص). لازم يطلع `0 FAIL`.
6. (بعد نجاح الفحص فقط) إذا تغيّرت عناوين كثيرة: شغّل `ow2_offsets.exe --gen-signatures` لتحديث التواقيع.

> نسخة احتياطية تلقائية: `src\offsets.hpp.bak` (يُنشأ عند كل تعديل أوتو). للرجوع: انسخه فوق `offsets.hpp`.

---

## 5) متى ترسل لي؟
أرسل `update_log.txt` أو `offsets_report.txt` إذا:
- `comp_decrypt` فشل، أو
- `sig:NAME : pattern no longer matches` (كل التوقيعات أو أغلبها)، أو
- `entities 0` مع إنك داخل ماتش، أو
- `entity_list` فشل وما فيه سطر `cand:`، أو
- أي شي غير واضح: صورة/التقرير كامل.

---

## 6) ملفات مهمة (كلها في `build\Release`)
| الملف | وظيفته |
|---|---|
| `update.bat` | التحديث السريع (أوتو + بناء + فحص) |
| `offsets_report.txt` | آخر تقرير فحص كامل |
| `update_log.txt` | سجل آخر تشغيل لـ update.bat |
| `signatures.ini` | التواقيع (تتولد بـ `--gen-signatures`) |
| `snapshot_before.txt` | لقطة حالة للمقارنة (`--snapshot before` / `--diff before`) |
| `..\..\src\offsets.hpp` | الأوفستات نفسها (المصدر) |
| `..\..\src\offsets.hpp.bak` | نسخة احتياطية تلقائية |
