#pragma once
#include <cstdint>
#include <vector>

#include "aim_math.hpp"
#include "process.hpp"

// =============================================================================
//  frame.hpp - frame reading (shared between aim_loop and the offset tools)
//  All reads are ReadProcessMemory only (no writes to the game).
// =============================================================================

struct Ent {
    uintptr_t addr = 0;
    Vec3  pos{};
    Vec3  head{};
    float hp = 0.f, hpMax = 0.f;         // total pools (health+armor+shields)
    float hpBase = 0.f, hpBaseMax = 0.f; // legacy read (0xE4 / 0xE0) for diagnostics
    uint32_t heroId = 0;
    int   team = 0;
    uint32_t flags = 0;
    uint32_t uid = 0;       // from the LINK component (+0xD4)
    uint32_t uidEnt = 0;    // from the entity itself (+0x138)
    bool  alive = false;
    bool  isLocal = false;
    float dist = 0.f;
    Vec2  screen{};
    bool  screenValid = false;
    // visibility probe: mid-head-height world point + its screen projection + occluded flag
    Vec3  rayProbe{};
    Vec2  screenRay{};
    bool  screenRayValid = false;
    bool  occluded = false;   // computed in aim_loop (GetPixel) - not read from memory
};

struct CompKeys {
    uint64_t key  = 0;
    uint8_t  bkey = 0;
    bool ok() const { return key != 0 && bkey != 0; }
};

// Component decryption keys (base + GKEY_PTR -> +COMP_KEY_OFF, and base + BYTE_KEY)
bool readCompKeys(const Process& proc, uintptr_t base, CompKeys& out);

// Decrypt a component (decrypt_component - constants for 2.26.0.1.156318)
uint64_t decryptComponent(const Process& proc, uintptr_t ent, int compId, uint64_t key, uint8_t bkey);

struct FrameData {
    bool     viewOk      = false;   // ViewMatrix read (view + proj)
    bool     viewRead    = false;   // matrix/proj read from p2
    Mat4     view{}, proj{}, vp{};
    Vec3     cam{};                 // camera world position (for the local player)
    float    focalPx   = 0.f;       // focal length in pixels from the projection matrix (0 = unavailable)
    uint32_t localUid    = 0;       // from gameadmin (may be 0 - unverified)
    uint64_t listPtr     = 0;       // *(base + ENTITY_LIST)
    uint32_t listCap     = 0;       // *(base + ENTITY_CAPACITY)
    bool     listRead    = false;   // entity array read succeeded
    std::vector<Ent> ents;
    int      localIdx    = -1;      // index of the local player inside ents (-1 = not found)
    uint32_t heroId      = 0;       // hero id of the local player
};

// Reads a full frame: ViewMatrix + local uid + entity list (with capacity) + entities + local player + hero.
// Returns false if the ViewMatrix or the entity array could not be read.
bool readFrameOnce(const Process& proc, uintptr_t base, const CompKeys& keys, FrameData& out,
                   int screenW, int screenH);
