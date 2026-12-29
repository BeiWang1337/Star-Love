#include "features/aim_curves.hpp"
#include <algorithm>
#include <cmath>

namespace star::features {

namespace {
int hash1D(int n) {
    n = (n << 13) ^ n;
    n = n * (n * n * 15731 + 789221) + 1376312589;
    return n & 0x7FFFFFFF;
}
} // namespace

float AimCurves::smoothstep(float edge0, float edge1, float x) {
    float denom = (std::max)(edge1 - edge0, 1e-4f);
    float t = std::clamp((x - edge0) / denom, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float AimCurves::smootherstep(float edge0, float edge1, float x) {
    float denom = (std::max)(edge1 - edge0, 1e-4f);
    float t = std::clamp((x - edge0) / denom, 0.0f, 1.0f);
    return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f);
}

float AimCurves::perlin1D(float x) {
    int i = static_cast<int>(std::floor(x));
    float f = x - static_cast<float>(i);
    float u = f * f * (3.0f - 2.0f * f);
    float a = static_cast<float>(hash1D(i)) / 2147483647.0f * 2.0f - 1.0f;
    float b = static_cast<float>(hash1D(i + 1)) / 2147483647.0f * 2.0f - 1.0f;
    return a + u * (b - a);
}

float AimCurves::computeGain(float distPx, float smooth) {
    float s = (std::max)(smooth, 1.0f);
    if (distPx < 1.2f) return 0.0f;
    // 近距离渐进抑制，中远距平滑加速
    float nearScale = smootherstep(1.2f, 18.0f, distPx);
    float midScale = 0.35f + 0.65f * smoothstep(12.0f, 140.0f, distPx);
    return (nearScale * midScale) / s;
}

void AimCurves::applySatisficingBias(float& targetDx,
                                     float& targetDy,
                                     float phase,
                                     const config::HumanizerConfig& cfg) {
    if (!cfg.enabled || cfg.satisficingBias <= 0.0f) return;
    float bx = perlin1D(phase);
    float by = perlin1D(phase + 73.7f);
    targetDx += bx * 4.5f * cfg.satisficingBias;
    targetDy += by * 2.5f * cfg.satisficingBias;
}

} // namespace star::features
