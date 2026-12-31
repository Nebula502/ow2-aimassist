#pragma once
#include <cstdint>
#include <vector>

#include "aim_math.hpp"
#include "process.hpp"

// =============================================================================
//  frame.hpp — قراءة الإطار (frame) المشتركة بين aim_loop و أدوات التحقق
//  كل القراءات ReadProcessMemory فقط (بدون أي كتابة على اللعبة).
// =============================================================================

struct Ent {
    uintptr_t addr = 0;
    Vec3  pos{};
    Vec3  head{};
    float hp = 0.f, hpMax = 0.f;         // إجمالي البرك (health+armor+shields)
    float hpBase = 0.f, hpBaseMax = 0.f; // القراءة القديمة (0xE4 / 0xE0) للتشخيص
    uint32_t heroId = 0;
    int   team = 0;
    uint32_t flags = 0;
    uint32_t uid = 0;       // من كومبوننت LINK (+0xD4)
    uint32_t uidEnt = 0;    // من الكيان نفسه (+0x138)
    bool  alive = false;
    bool  isLocal = false;
    float dist = 0.f;
    Vec2  screen{};
    bool  screenValid = false;
    // نقطة فحص الرؤية: منتصف ارتفاع الرأس وإسقاطها على الشاشة + هل محجوبة خلف جدار؟
    Vec3  rayProbe{};
    Vec2  screenRay{};
    bool  screenRayValid = false;
    bool  occluded = false;   // تُحسب في aim_loop (GetPixel) — ليست قراءة من الذاكرة
};

struct CompKeys {
    uint64_t key  = 0;
    uint8_t  bkey = 0;
    bool ok() const { return key != 0 && bkey != 0; }
};

// مفاتيح فك تشفير الكومبوننتس (base + GKEY_PTR → +COMP_KEY_OFF، و base + BYTE_KEY)
bool readCompKeys(const Process& proc, uintptr_t base, CompKeys& out);

// فك تشفير كومبوننت (decrypt_component — ثوابت 2.26.0.1.156318)
uint64_t decryptComponent(const Process& proc, uintptr_t ent, int compId, uint64_t key, uint8_t bkey);

struct FrameData {
    bool     viewOk      = false;   // ViewMatrix مقروءة (view + proj)
    bool     viewRead    = false;   // matrix/proj read من p2
    Mat4     view{}, proj{}, vp{};
    Vec3     cam{};                 // موضع الكاميرا في العالم (للاعب المحلي)
    float    focalPx   = 0.f;       // البعد البؤري بالبكسل من مصفوفة الإسقاط (0 = غير متاح)
    uint32_t localUid    = 0;       // من gameadmin (قد يكون 0 — غير محقق)
    uint64_t listPtr     = 0;       // *(base + ENTITY_LIST)
    uint32_t listCap     = 0;       // *(base + ENTITY_CAPACITY)
    bool     listRead    = false;   // قراءة مصفوفة الكيانات نجحت
    std::vector<Ent> ents;
    int      localIdx    = -1;      // فهرس اللاعب المحلي داخل ents (-1 = غير موجود)
    uint32_t heroId      = 0;       // hero id للاعب المحلي
};

// يقرأ إطاراً كاملاً: ViewMatrix + local uid + قائمة الكيانات (وسعتها) + الكيانات + اللاعب المحلي + الشخصية.
// يرجع false إذا لم يمكن قراءة ViewMatrix أو مصفوفة الكيانات.
bool readFrameOnce(const Process& proc, uintptr_t base, const CompKeys& keys, FrameData& out,
                   int screenW, int screenH);
