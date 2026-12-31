#pragma once
#include <cstdint>

// =============================================================================
//  offsets.hpp — Overwatch 2 build 2.26.0.1.156318 (Battle.net)
//  المصدر: منشورات UnknownCheats (صفحة 401 — 17 ديسمبر 2026: thanos122 #8013,
//          maisonp2c #8014, palacestreet #8012) + تحقق مباشر على اللعبة.
//  ملاحظة: هذه الثوابت خاصة بهذه البنية فقط — أي تحديث جديد للعبة يغيّرها.
// =============================================================================
namespace offsets {

// ---- statics (module-relative) ----
inline constexpr uint64_t ENTITY_LIST            = 0x3B85A38;
inline constexpr uint64_t ENTITY_CAPACITY        = 0x3B85A24;
inline constexpr uint64_t ENTITY_LIVE_COUNT      = 0x3B85A28;
inline constexpr uint64_t CAMERA_ENC             = 0x3B1BA68;
inline constexpr uint64_t CLIENT_GAME            = 0x3CE9D50;
inline constexpr uint64_t GLOBAL_ADMIN           = 0x3CEFAC0;
inline constexpr uint64_t GKEY_PTR               = 0x3CE9C58;
inline constexpr uint64_t BYTE_KEY               = 0x39B2B70;
inline constexpr uint64_t COMP_KEY_OFF           = 0x160;
inline constexpr uint64_t VIS_GKEY_OFF           = 0x11E;

// ---- ViewMatrix ----
inline constexpr uint64_t VM_XOR                 = 0x11C0CFE8A1685046ULL;
inline constexpr uint64_t VM_ADD                 = 0xC0C83EB0314B1100ULL;
inline constexpr uint64_t VM_OFF1                = 0x20;
inline constexpr uint64_t VM_OFF2                = 0x48;
inline constexpr uint64_t VM_MATRIX_OFF          = 0x140;
inline constexpr uint64_t VM_PROJ_OFF            = 0xB0;
inline constexpr bool     VM_ROW_VECTOR          = false; // مصفوفة view*proj تُستخدم بصيغة row-vector

// ---- Component decryption (decrypt_component) ----
inline constexpr uint64_t COMP_C1                = 0x94DB36170FFAB21EULL;
inline constexpr uint64_t COMP_C2                = 0x463E2BD6088F846BULL;
inline constexpr uint64_t COMP_C3                = 0x4BEC3AE71AADD6B2ULL;
inline constexpr int      COMP_R1                = 34;
inline constexpr int      COMP_R2                = 46;
inline constexpr int      COMP_R3                = 59;

// ---- entity layout ----
inline constexpr uint64_t ENT_COMP_BASE          = 0x80;
inline constexpr uint64_t ENT_BITMAP             = 0x110;
inline constexpr uint64_t ENT_INDEX              = 0x130;
inline constexpr uint64_t ENT_UID                = 0x138;
inline constexpr int      MAX_ENTITIES           = 2048;

// ---- component ids (2.26.0.1.156318) ----
inline constexpr int COMP_MOVEMENT               = 0x01; // Transform: worldPos @ +0x130
inline constexpr int COMP_TEAM                   = 0x20; // flags @ +0x58 (bit23=1, bit24=2)
inline constexpr int COMP_LINK                   = 0x33; // uid @ +0xD4
inline constexpr int COMP_VISIBILITY             = 0x35;
inline constexpr int COMP_HEALTH                 = 0x3A; // pools @ +0xDC (10 × 0x18: max@+0, cur@+8)
inline constexpr int COMP_CONTROLLER             = 0x43;
inline constexpr int COMP_HERO                   = 0x82; // heroId @ +0xD0 (u32 & 0xFFFF)
inline constexpr int COMP_HERO_FALLBACK          = 0x53; // احتياطي حسب دامب UC (hero_fallback)

// ---- field offsets ----
inline constexpr uint64_t OFF_POS                = 0x130; // Transform worldPos (Vec3)
inline constexpr uint64_t OFF_HEALTH_MAX         = 0xE0;
inline constexpr uint64_t OFF_HEALTH             = 0xE4;
// برك الصحة (health pools) — dumper: pool_base_off 0xDC, count 10, stride 0x18, max@+0, cur@+8
inline constexpr uint64_t OFF_HEALTH_POOL_BASE   = 0xDC;
inline constexpr int      HEALTH_POOL_COUNT      = 10;
inline constexpr uint64_t HEALTH_POOL_STRIDE     = 0x18;
inline constexpr uint64_t HEALTH_POOL_MAX_OFF    = 0x0;
inline constexpr uint64_t HEALTH_POOL_CUR_OFF    = 0x8;
inline constexpr uint64_t OFF_TEAM_FLAGS         = 0x58;
inline constexpr uint64_t OFF_UID                = 0xD4;
inline constexpr uint64_t OFF_HERO_ID            = 0xD0;

// ---- gameadmin (local uid) ----
inline constexpr uint64_t GA_OFF1                = 0x30;
inline constexpr uint64_t GA_C1                  = 0x9BDD9FF29A7778A2ULL;
inline constexpr uint64_t GA_C2                  = 0xBCA8A4FB96D856EAULL;
inline constexpr uint64_t GA_C3                  = 0x2C71644B342B9689ULL;
inline constexpr uint64_t GA_LOCAL_UID_OFF       = 0x2F0;

// ---- fallback for head height if no bones ----
inline constexpr float    HEAD_HEIGHT            = 1.6f;  // needs verification

} // namespace offsets
