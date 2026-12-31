#pragma once
#include <cmath>

struct Vec2 { float x = 0.f, y = 0.f; };
struct Vec3 { float x = 0.f, y = 0.f, z = 0.f; };
struct Mat4 { float m[16]{}; };

// Aim angles: pitch (up/down) and yaw (left/right), in degrees.
struct Angle { float pitch = 0.f, yaw = 0.f; };

namespace math {

constexpr float kPi      = 3.14159265358979323846f;
constexpr float kDeg2Rad = kPi / 180.f;
constexpr float kRad2Deg = 180.f / kPi;

// Converts a world position to screen coordinates.
// rowVector = true  -> row-vector matrix (translation in the last column)
// rowVector = false -> column-vector matrix (translation in the last row)
// Returns {-1,-1} when the target is behind the camera (w <= 0).
Vec2 worldToScreen(const Vec3& world, const Mat4& view, int screenW, int screenH, bool rowVector);

// Angle from one point to another (pitch/yaw in degrees).
// Note: the pitch sign depends on the game's axes — (needs verification) via verbose mode.
Angle angleTo(const Vec3& from, const Vec3& to);

float normalizeYaw(float yaw);       // returns the angle in [-180, 180]
float wrapDelta(float delta);        // wraps an angle difference into [-180, 180]
float dist3(const Vec3& a, const Vec3& b);
float dist2(const Vec2& a, const Vec2& b);

} // namespace math
