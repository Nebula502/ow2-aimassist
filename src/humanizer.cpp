#include "humanizer.hpp"

#include <algorithm>
#include <cmath>

Humanizer::Humanizer(uint32_t seed) : rng_(seed ? seed : 0x9E3779B9u) {}

float Humanizer::uniform(float lo, float hi) {
    std::uniform_real_distribution<float> d(lo, hi);
    return d(rng_);
}

int Humanizer::uniformInt(int lo, int hi) {
    if (hi <= lo) return lo;
    std::uniform_int_distribution<int> d(lo, hi);
    return d(rng_);
}

int Humanizer::jitterPixels(float sigma) {
    if (sigma <= 0.f) return 0;
    std::normal_distribution<float> d(0.f, sigma);
    float v = d(rng_);
    v = std::clamp(v, -3.f * sigma, 3.f * sigma);
    return static_cast<int>(std::lround(v));
}

float Humanizer::stepFraction(float baseFraction) {
    if (baseFraction <= 0.f) return 0.f;
    const float factor = uniform(0.75f, 1.25f);
    float f = baseFraction * factor;
    return std::clamp(f, 0.01f, 0.95f);
}

float Humanizer::angleNoise(float sigmaDeg) {
    if (sigmaDeg <= 0.f) return 0.f;
    std::normal_distribution<float> d(0.f, sigmaDeg);
    float v = d(rng_);
    return std::clamp(v, -3.f * sigmaDeg, 3.f * sigmaDeg);
}
