#include "aim_math.hpp"

#include <algorithm>

namespace math {

Vec2 worldToScreen(const Vec3& w, const Mat4& v, int screenW, int screenH, bool rowVector) {
    float cx = 0.f, cy = 0.f, cw = 0.f;

    if (rowVector) {
        // v' = v * M  (translation in m[3], m[7], m[11])
        cx = w.x * v.m[0] + w.y * v.m[1] + w.z * v.m[2] + v.m[3];
        cy = w.x * v.m[4] + w.y * v.m[5] + w.z * v.m[6] + v.m[7];
        cw = w.x * v.m[12] + w.y * v.m[13] + w.z * v.m[14] + v.m[15];
    } else {
        // v' = M * v  (translation in m[12], m[13], m[14])
        cx = v.m[0] * w.x + v.m[4] * w.y + v.m[8]  * w.z + v.m[12];
        cy = v.m[1] * w.x + v.m[5] * w.y + v.m[9]  * w.z + v.m[13];
        cw = v.m[3] * w.x + v.m[7] * w.y + v.m[11] * w.z + v.m[15];
    }

    if (cw < 0.001f) {
        return Vec2{ -1.f, -1.f }; // behind the camera
    }

    const float ndcX = cx / cw;
    const float ndcY = cy / cw;

    Vec2 out;
    out.x = (ndcX * 0.5f + 0.5f) * static_cast<float>(screenW);
    out.y = (1.f - (ndcY * 0.5f + 0.5f)) * static_cast<float>(screenH);
    return out;
}

Angle angleTo(const Vec3& from, const Vec3& to) {
    const float dx = to.x - from.x;
    const float dy = to.y - from.y;
    const float dz = to.z - from.z;

    const float horiz = std::sqrt(dx * dx + dy * dy);

    Angle a;
    a.yaw   = std::atan2(dy, dx) * kRad2Deg;
    a.pitch = std::atan2(-dz, horiz) * kRad2Deg; // pitch sign: needs verification
    return a;
}

float normalizeYaw(float yaw) {
    while (yaw > 180.f)  yaw -= 360.f;
    while (yaw < -180.f) yaw += 360.f;
    return yaw;
}

float wrapDelta(float delta) {
    return normalizeYaw(delta);
}

float dist3(const Vec3& a, const Vec3& b) {
    const float dx = a.x - b.x;
    const float dy = a.y - b.y;
    const float dz = a.z - b.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

float dist2(const Vec2& a, const Vec2& b) {
    const float dx = a.x - b.x;
    const float dy = a.y - b.y;
    return std::sqrt(dx * dx + dy * dy);
}

} // namespace math
