# دليل "اعملها بنفسك" — تحديث الأوفستات بدوني (ow2-aimassist)

> كل الخطوات من مجلد: `C:\Users\PCD\AppData\Roaming\Sam666\workspace\ow2-aimassist\build\Release`

---

## الخطوة 0 — قبل أي باتش (احتياط)
انسخ مجلد `build\Release` كامل مع ملف `src\offsets.hpp` إلى مجلد اسمه `backup_good\`
(هذي نسختك "الشغالة" للرجوع).

---

## الخطوة 1 — شغّل التحديث التلقائي
1. افتح اللعبة وادخل **ماتش** (مو القائمة).
2. دبل كلك على: `update.bat`  (شغّله كمسؤول: كلك يمين → Run as administrator).
3. شوف آخر سطر في النافذة:
   - `RESULT: 17 OK, 0 SUSPECT, 0 FAIL` → **خلص. لا تسوي شي ثاني.**
   - فيه `FAIL` → كمّل الخطوة 2.

---

## الخطوة 2 — وين الفشل؟
افتح `offsets_report.txt` ودوّر على **أول** سطر فيه `[FAIL]`.
اكتب لنفسك اسم الفحص اللي طلع FAIL، وطابق على الجدول تحت:

### 2.1 فحوصات الأوفستات (تتصلح من نفس الأدوات)
| الفحص | الحل بدوني |
|---|---|
| `attach` | شغّل الأداة كمسؤول وتأكد اللعبة شغالة |
| `entity_list` | السطر اللي بعده يعطيك `cand: ENTITY_LIST = 0xNEW …` → عدّل الرقم في `offsets.hpp` (الخطوة 3) → `update.bat` |
| `capacity` | شغّل `ow2_offsets.exe --scan-capacity` → خذ سطر `candidate rva=0x… value=…` اللي قيمته قوة 2 → عدّل `ENTITY_CAPACITY` في `offsets.hpp` → `update.bat` |
| `hp` | شغّل `ow2_offsets.exe --calibrate` → في قسم `[hp]` خذ الإزاحات اللي قيمتها تساوي صحتك (مثلاً 250) → عدّل `OFF_HEALTH` (القيمة الحالية) و`OFF_HEALTH_MAX` |
| `team` | `--calibrate` → قسم `[team]` → خذ الإزاحة اللي `(v>>23)&3` = 1 أو 2 (والأنسب نفس بتات الفريق) → عدّل `OFF_TEAM_FLAGS` (الحالة الحالية 0x58) |
| `unique_id` | `--calibrate` → سطر `ent+0x138` (قسم `[uid ent+0x120..0x160]`) → خذ الإزاحة الثابتة ≠ 0 → عدّل `ENT_UID` |
| `hero_id` | إذا رقم الشخصية جديد: افتح `src\heroes.cpp` وأضف سطر `{ 0xXXXX, "الاسم" },` قبل القوس الأخير → `update.bat` |
| `sig:NAME` (DIFFERS) | خذ `cand: NAME = 0xNEW` → عدّل نفس الاسم في `offsets.hpp` → `update.bat` |
| `sig:NAME` (no match) | التوقيع نفسه قديم: بعد ما تخلّص كل الأوفستات (الفحص يطلع 0 FAIL) شغّل `ow2_offsets.exe --gen-signatures` ثم `update.bat` |
| `entities` وطلعت 0 | أول شي: تأكد إنك داخل ماتش وليس القائمة. إذا داخل ماتش → روح للحالة 2.2 |

### 2.2 فحوصات "عميقة" (تحتاج أرقام جديدة من صفحة UC للبناء الجديد)
| الفحص | الحل |
|---|---|
| `comp_decrypt` | ثوابت فك التشفير تغيّرت → أرقام `component.ops` من الصفحة (انظر الخطوة 4) |
| `comp_keys` (بعد `update.bat`) | `COMP_KEY_OFF` أو مفتاح `GKEY_PTR` تغيّر → أرقام من الصفحة |
| `entities 0` وأنت داخل ماتش | أرقام الكومبوننتس (`ids.*`) أو `component.*` تغيّرت → الخطوة 4 |
| `local_player` فشل | `OFF_POS` أو كومبوننت `movement` → الخطوة 4 |
| `position` فشل | `OFF_POS` → الخطوة 4 |

---

## الخطوة 3 — كيف تعدّل offsets.hpp (يدوياً)
1. افتح: `..\..\src\offsets.hpp` بـ Notepad (كلك يمين → Open with → Notepad).
2. دوّر (Ctrl+F) على الاسم، مثلاً `ENTITY_LIST`. السطر شكله:
   ```
   inline constexpr uint64_t ENTITY_LIST            = 0x3B85A38;
   ```
3. بدّل الرقم اللي بعد `=` فقط (مثلاً `0x3D12345`) — لا تلمس أي شي ثاني.
4. احفظ (Ctrl+S).
5. شغّل `update.bat` → لازم `0 FAIL`.

> للرجوع: انسخ `src\offsets.hpp.bak` فوق `offsets.hpp` (يُنشأ تلقائياً عند كل تعديل أوتو).

---

## الخطوة 4 — أرقام من صفحة UC (للحالات 2.2)
1. افتح المتصفح على موضوع UnknownCheats:
   `"Overwatch 2 Reversal, Structs and Offsets"` → افتح **آخر صفحة**.
2. دوّر في الصفحة على آخر بلوك JSON منشور من **live-dumper** (فيه `"ids"`, `"hero"`, `"health"`, `"component"`, `"entity"`).
3. خُذ الأرقام منه وضعها في `offsets.hpp` بهذا المطابقة:

| مفتاح JSON | ثابت offsets.hpp |
|---|---|
| `ids.health` | `COMP_HEALTH` |
| `ids.team` | `COMP_TEAM` |
| `ids.link` | `COMP_LINK` |
| `ids.hero` | `COMP_HERO` |
| `ids.hero_fallback` | `COMP_HERO_FALLBACK` |
| `ids.movement` | `COMP_MOVEMENT` (جرّب القيمة؛ لازم `comp_decrypt` تنجح) |
| `ids.controller` | `COMP_CONTROLLER` |
| `entity.admin_rva` | `ENTITY_LIST` |
| `entity.uid_entity_off` | `ENT_UID` |
| `component.bitmap_off` | `ENT_BITMAP` |
| `component.index_off` | `ENT_INDEX` |
| `component.table_off` | `ENT_COMP_BASE` |
| `component.ops` (xor/add/ror) | `COMP_C1`, `COMP_C2`, `COMP_C3`, `COMP_R1`, `COMP_R2`, `COMP_R3` |
| `health.pool_base_off` | `OFF_HEALTH_POOL_BASE` |
| `health.pool_stride` | `HEALTH_POOL_STRIDE` |
| `health.pool_cur_off` / `pool_max_off` | `HEALTH_POOL_CUR_OFF` / `HEALTH_POOL_MAX_OFF` |
| `hero.off` | `OFF_HERO_ID` |
| `team.off` | `OFF_TEAM_FLAGS` |
| `movement.position_off` | `OFF_POS` |
| `entity.local_uid.rva` | `CLIENT_GAME` |
| `entity.local_uid.deref_off` | `GA_OFF1` |
| `entity.local_uid.uid_off` | `GA_LOCAL_UID_OFF` |
| قسم `view` في نفس البلوك | `CAMERA_ENC`, `VM_XOR`, `VM_ADD`, `VM_OFF1`, `VM_OFF2`, `VM_MATRIX_OFF`, `VM_PROJ_OFF` |
| `entity.local_uid.ops` | `GA_C1`, `GA_C2`, `GA_C3` (اختياري — نحن نعتمد على القرب من الكاميرا) |

4. بعد ما تعدّل → `update.bat` → لازم `0 FAIL`.
5. إذا نجح → `ow2_offsets.exe --gen-signatures` (لتوليد تواقيع جديدة للبناء الجديد) ثم `update.bat` مرة ثانية للتأكيد.

---

## الخطوة 5 — الأوامر (نسخ/لصق في PowerShell من مجلد Release)
```
cd "C:\Users\PCD\AppData\Roaming\Sam666\workspace\ow2-aimassist\build\Release"
ow2_offsets.exe --verify
ow2_offsets.exe --autoupdate
ow2_offsets.exe --find-offsets
ow2_offsets.exe --scan-capacity
ow2_offsets.exe --calibrate
ow2_offsets.exe --dump-heroes
ow2_offsets.exe --gen-signatures
ow2_offsets.exe --snapshot before
ow2_offsets.exe --diff before
```

---

## الخطوة 6 — قائمة تحقق أخيرة
- [ ] `--verify` → `RESULT: … 0 FAIL`
- [ ] `--find-offsets` → `RESULT: OK`
- [ ] شغّلت `--gen-signatures` بعد التغيير (إذا تغيّرت عناوين)
- [ ] جرّبت `ow2_aimassist.exe` في اللعبة (يشتغل)

---

## لو كل شي فشل
- رجّع النسخة القديمة: انسخ محتوى `backup_good\` فوق الملفات.
- أو أرسل لي `update_log.txt` + `offsets_report.txt` (يصير أسهل وأسرع).
