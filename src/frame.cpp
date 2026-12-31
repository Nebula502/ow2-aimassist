#include "frame.hpp"

#include <cmath>
#include <cstring>

#include "offsets.hpp"

namespace {

inline uint64_t rotr64(uint64_t v, int n) { return (v >> n) | (v << (64 - n)); }

inline int popcnt64(uint64_t x) { int c = 0; while (x) { x &= x - 1; ++c; } return c; }

// row-major matrix multiply: c[r][c] = sum a[r][k]*b[k][c]
Mat4 matMul(const Mat4& a, const Mat4& b) {
    Mat4 r{};
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j) {
            float s = 0.f;
            for (int k = 0; k < 4; ++k) s += a.m[i * 4 + k] * b.m[k * 4 + j];
            r.m[i * 4 + j] = s;
        }
    return r;
}

} // namespace

bool readCompKeys(const Process& proc, uintptr_t base, CompKeys& out) {
    out = CompKeys{};
    uint64_t keyA = 0, ckey = 0;
    uint8_t cbkey = 0;
    proc.read<uint64_t>(base + offsets::GKEY_PTR, keyA);
    if (keyA) proc.read<uint64_t>(keyA + offsets::COMP_KEY_OFF, ckey);
    proc.read<uint8_t>(base + offsets::BYTE_KEY, cbkey);
    out.key  = ckey;
    out.bkey = cbkey;
    return out.key != 0;
}

uint64_t decryptComponent(const Process& proc, uintptr_t ent, int compId, uint64_t key, uint8_t bkey) {
    const uint32_t group = static_cast<uint32_t>(compId) >> 6;
    const uint64_t bitMask = 1ULL << (static_cast<uint32_t>(compId) & 0x3Fu);

    uint64_t bitmap = 0;
    if (!proc.read<uint64_t>(ent + offsets::ENT_BITMAP + group * 8, bitmap)) return 0;
    if (!(bitmap & bitMask)) return 0;

    uint8_t idx8 = 0;
    if (!proc.read<uint8_t>(ent + offsets::ENT_INDEX + group, idx8)) return 0;

    uint64_t table = 0;
    if (!proc.read<uint64_t>(ent + offsets::ENT_COMP_BASE, table) || table < 0x10000) return 0;

    const uint64_t finalIdx = static_cast<uint64_t>(idx8) + static_cast<uint64_t>(popcnt64(bitmap & (bitMask - 1)));

    uint64_t enc = 0;
    if (!proc.read<uint64_t>(table + finalIdx * 8, enc) || enc == 0) return 0;

    uint64_t v = enc;
    v ^= offsets::COMP_C1;
    v += offsets::COMP_C2;
    v  = rotr64(v, offsets::COMP_R1);
    v += offsets::COMP_C3;
    v  = rotr64(v, offsets::COMP_R2);
    v ^= static_cast<uint64_t>(bkey);
    v ^= key;
    v  = rotr64(v, offsets::COMP_R3);
    return v;
}

bool readFrameOnce(const Process& proc, uintptr_t base, const CompKeys& keys, FrameData& out,
                   int screenW, int screenH) {
    out = FrameData{};

    // ---- ViewMatrix ----
    uint64_t enc = 0;
    if (!proc.read<uint64_t>(base + offsets::CAMERA_ENC, enc) || !enc) return false;
    const uint64_t dec = (enc ^ offsets::VM_XOR) + offsets::VM_ADD;
    uint64_t p1 = 0, p2 = 0;
    proc.read<uint64_t>(dec + offsets::VM_OFF1, p1);
    if (p1) proc.read<uint64_t>(p1 + offsets::VM_OFF2, p2);
    if (!p2) return false;

    if (!proc.read<Mat4>(p2 + offsets::VM_MATRIX_OFF, out.view)) return false;
    proc.read<Mat4>(p2 + offsets::VM_PROJ_OFF, out.proj);
    out.viewOk = true;
    out.vp = matMul(out.view, out.proj);

    // focal length (pixels) from the projection matrix: f = proj.m[5] * (screenH/2)
    {
        const float sy = std::fabs(out.proj.m[5]);
        if (sy > 0.2f && sy < 20.f) out.focalPx = sy * (screenH * 0.5f);
    }

    // Matrix is stored row-major as row-vector: p_view = p * M, translation in m[12],m[13],m[14]
    // Camera position: C * R + t = 0  =>  C = -t * R^T
    out.cam = Vec3{
        -(out.view.m[12] * out.view.m[0] + out.view.m[13] * out.view.m[1] + out.view.m[14] * out.view.m[2]),
        -(out.view.m[12] * out.view.m[4] + out.view.m[13] * out.view.m[5] + out.view.m[14] * out.view.m[6]),
        -(out.view.m[12] * out.view.m[8] + out.view.m[13] * out.view.m[9] + out.view.m[14] * out.view.m[10]),
    };

    // ---- local uid (gameadmin) ----
    uint64_t gaA = 0, ga = 0;
    proc.read<uint64_t>(base + offsets::CLIENT_GAME, gaA);
    if (gaA) {
        proc.read<uint64_t>(gaA + offsets::GA_OFF1, ga);
        ga  = rotr64(ga, 36);
        ga += offsets::GA_C1;
        ga  = rotr64(ga, 54);
        ga += offsets::GA_C2;
        ga  ^= offsets::GA_C3;
    }
    if (ga) proc.read<uint32_t>(ga + offsets::GA_LOCAL_UID_OFF, out.localUid);
    out.localUid &= 0x7FFFFFFFu;

    // ---- entity list ----
    proc.read<uint64_t>(base + offsets::ENTITY_LIST, out.listPtr);

    uint32_t listCap = 2048;
    if (!proc.read<uint32_t>(base + offsets::ENTITY_CAPACITY, listCap) || listCap < 64) listCap = 2048;
    if (listCap > 16384) listCap = 16384;
    out.listCap = listCap;

    // Read the whole array in one call - each entry is 16 bytes: [qword ptr][qword flags]
    std::vector<uint64_t> raw(static_cast<size_t>(listCap) * 2, 0);
    bool haveSlots = false;
    if (out.listPtr >= 0x10000) haveSlots = proc.readBytes(out.listPtr, raw.data(), raw.size() * sizeof(uint64_t));
    out.listRead = haveSlots;
    if (!haveSlots) return true; // view ok but the array could not be read

    out.ents.reserve(64);
    for (size_t si = 0; si < static_cast<size_t>(listCap); ++si) {
        const uint64_t e = raw[si * 2];
        if (e < 0x10000) continue;

        uint64_t bm = 0;
        if (!proc.read<uint64_t>(e + offsets::ENT_BITMAP, bm)) continue;
        if (!(bm & (1ULL << offsets::COMP_HEALTH))) continue;

        const uint64_t hpComp = decryptComponent(proc, e, offsets::COMP_HEALTH, keys.key, keys.bkey);
        if (hpComp < 0x10000) continue;
        float hp = 0.f, hpMax = 0.f;
        if (!proc.read<float>(hpComp + offsets::OFF_HEALTH, hp)) continue;
        if (!proc.read<float>(hpComp + offsets::OFF_HEALTH_MAX, hpMax)) continue;

        // Full health pools (health + armor + shields) - single block read
        // (dumper: pool_base 0xDC, 10 pools x 0x18 - max@+0, cur@+8)
        float poolCur = 0.f, poolMax = 0.f;
        {
            constexpr size_t kPoolsBytes = static_cast<size_t>(offsets::HEALTH_POOL_COUNT) * offsets::HEALTH_POOL_STRIDE;
            unsigned char pb[kPoolsBytes];
            if (proc.readBytes(hpComp + offsets::OFF_HEALTH_POOL_BASE, pb, kPoolsBytes)) {
                for (int pi = 0; pi < offsets::HEALTH_POOL_COUNT; ++pi) {
                    float mx = 0.f, cu = 0.f;
                    std::memcpy(&mx, pb + pi * offsets::HEALTH_POOL_STRIDE + offsets::HEALTH_POOL_MAX_OFF, 4);
                    std::memcpy(&cu, pb + pi * offsets::HEALTH_POOL_STRIDE + offsets::HEALTH_POOL_CUR_OFF, 4);
                    if (mx > 0.01f && mx < 5000.f && cu >= 0.f && cu < 5000.f) { poolMax += mx; poolCur += cu; }
                }
            }
        }
        const bool usePools = (poolMax > 0.01f && poolMax < 2000.f && poolMax + 0.5f >= hpMax);
        const float totMax = usePools ? poolMax : hpMax;
        const float totCur = usePools ? poolCur : hp;
        if (!(totMax > 1.f && totMax < 2000.f)) continue;

        Ent ent;
        ent.addr = e;
        ent.hp = totCur; ent.hpMax = totMax;
        ent.hpBase = hp; ent.hpBaseMax = hpMax;
        ent.alive = totCur > 0.01f;

        const uint64_t teamComp = decryptComponent(proc, e, offsets::COMP_TEAM, keys.key, keys.bkey);
        if (teamComp >= 0x10000) {
            uint32_t fl = 0;
            if (proc.read<uint32_t>(teamComp + offsets::OFF_TEAM_FLAGS, fl)) {
                ent.flags = fl;
                if (fl & (1u << 23)) ent.team = 1;
                else if (fl & (1u << 24)) ent.team = 2;
                else ent.team = static_cast<int>(fl & 0xFF) + 10;
            }
        }

        const uint64_t linkComp = decryptComponent(proc, e, offsets::COMP_LINK, keys.key, keys.bkey);
        if (linkComp >= 0x10000) proc.read<uint32_t>(linkComp + offsets::OFF_UID, ent.uid);
        proc.read<uint32_t>(e + offsets::ENT_UID, ent.uidEnt);

        const uint64_t xform = decryptComponent(proc, e, offsets::COMP_MOVEMENT, keys.key, keys.bkey);
        if (xform < 0x10000) continue;
        if (!proc.read<Vec3>(xform + offsets::OFF_POS, ent.pos)) continue;

        ent.isLocal = (out.localUid != 0 && (ent.uid == out.localUid || ent.uidEnt == out.localUid));

        ent.head = ent.pos;
        ent.head.y += offsets::HEAD_HEIGHT;

        ent.screen = math::worldToScreen(ent.head, out.vp, screenW, screenH, offsets::VM_ROW_VECTOR);
        ent.screenValid = !(ent.screen.x == -1.f && ent.screen.y == -1.f);

        // Visibility ray probe: a point on the body line (half the head height) - projected later
        // and used by the wall check (target behind a wall?) in aim_loop via GetPixel.
        ent.rayProbe = ent.pos;
        ent.rayProbe.y += offsets::HEAD_HEIGHT * 0.5f;

        out.ents.push_back(ent);
    }

    // ---- local player ----
    // Best guess: the player is the entity closest to the camera horizontally (camera at eye height, x,z ~ 0)
    {
        float bestD = 1.0f;
        for (size_t i = 0; i < out.ents.size(); ++i) {
            auto& e = out.ents[i];
            const float dx = e.pos.x - out.cam.x, dz = e.pos.z - out.cam.z;
            const float dh = std::sqrt(dx * dx + dz * dz);
            if (dh < bestD) { bestD = dh; out.localIdx = static_cast<int>(i); }
        }
    }
    if (out.localIdx < 0) {
        for (size_t i = 0; i < out.ents.size(); ++i) {
            if (out.ents[i].isLocal) { out.localIdx = static_cast<int>(i); break; }
        }
    }
    if (out.localIdx < 0) {
        for (size_t i = 0; i < out.ents.size(); ++i) {
            const uint64_t c = decryptComponent(proc, out.ents[i].addr, offsets::COMP_CONTROLLER, keys.key, keys.bkey);
            if (c >= 0x10000) { out.localIdx = static_cast<int>(i); break; }
        }
    }

    // ---- hero id (per-hero profiles) ----
    if (out.localIdx >= 0) {
        Ent& local = out.ents[static_cast<size_t>(out.localIdx)];
        uint64_t hc = decryptComponent(proc, local.addr, offsets::COMP_HERO, keys.key, keys.bkey);
        if (hc < 0x10000) hc = decryptComponent(proc, local.addr, offsets::COMP_HERO_FALLBACK, keys.key, keys.bkey);
        if (hc >= 0x10000) {
            uint32_t hv = 0;
            if (proc.read<uint32_t>(hc + offsets::OFF_HERO_ID, hv)) out.heroId = hv & 0xFFFFu;
        }
        local.heroId = out.heroId;

        for (auto& e : out.ents) {
            e.dist = math::dist3(local.pos, e.pos);
            e.screenRay = math::worldToScreen(e.rayProbe, out.vp, screenW, screenH, offsets::VM_ROW_VECTOR);
            e.screenRayValid = !(e.screenRay.x == -1.f && e.screenRay.y == -1.f);
        }
    }

    return true;
}
