#pragma once
#include <cstdint>
#include <random>

// -----------------------------------------------------------------------------
//  Humanizer - adds randomness and smoothing to the mouse movement so it looks human.
//  Thread-safety: NOT thread-safe - used from one loop only (the aim thread).
// -----------------------------------------------------------------------------
class Humanizer {
public:
    explicit Humanizer(uint32_t seed);

    float uniform(float lo, float hi);          // random float in [lo, hi)
    int   uniformInt(int lo, int hi);           // random int in [lo, hi]

    // Gaussian jitter in pixels, clamped to +/-3*sigma
    int   jitterPixels(float sigma);

    // Fraction of the remaining error corrected this frame.
    // baseFraction is smooth_factor from the settings (0.05 = very very smooth).
    // Result = baseFraction * random(0.75, 1.25) clamped to [0.01, 0.95]
    float stepFraction(float baseFraction);

    // Small angle noise (degrees) added to the final target - 0 = disabled
    float angleNoise(float sigmaDeg);

private:
    std::mt19937 rng_;
};
