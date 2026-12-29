#include "features/humanizer.hpp"
#include <algorithm>
#include <cmath>

namespace star::features {

Humanizer::Humanizer()
    : rng_(std::random_device{}()) {}

void Humanizer::reset() {
    reactionTimer_ = 0.0f;
    springVelX_ = 0.0f;
    springVelY_ = 0.0f;
    residualX_ = 0.0f;
    residualY_ = 0.0f;
}

void Humanizer::process(float rawDx,
                        float rawDy,
                        float dtSec,
                        bool targetChanged,
                        const config::HumanizerConfig& cfg,
                        int& outStepX,
                        int& outStepY) {
    dtSec = std::clamp(dtSec, 0.0005f, 0.05f);

    if (!cfg.enabled) {
        residualX_ += rawDx;
        residualY_ += rawDy;
        outStepX = static_cast<int>(std::trunc(residualX_));
        outStepY = static_cast<int>(std::trunc(residualY_));
        residualX_ -= static_cast<float>(outStepX);
        residualY_ -= static_cast<float>(outStepY);
        return;
    }

    // 1. 切换目标时的反应延迟渐变
    if (targetChanged) {
        reactionTimer_ = (std::max)(0.0f, cfg.reactionDelayMs * 0.001f);
    }
    float ramp = 1.0f;
    if (reactionTimer_ > 0.0f) {
        reactionTimer_ = (std::max)(0.0f, reactionTimer_ - dtSec);
        float totalDelay = (std::max)(0.02f, cfg.reactionDelayMs * 0.001f);
        ramp = 1.0f - (reactionTimer_ / totalDelay);
        ramp = std::clamp(ramp * ramp, 0.05f, 1.0f);
    }

    // 2. 生理性手抖（正弦叠加微量随机游走）
    tremorPhase_ += dtSec * cfg.tremorFreqHz * 6.2831853f;
    if (tremorPhase_ > 628.3185f) tremorPhase_ -= 628.3185f;
    float dist = std::hypot(rawDx, rawDy);
    float tremorGate = std::clamp(dist / 8.0f, 0.15f, 1.0f);
    float tremorX = std::sin(tremorPhase_) * cfg.tremorAmplitude * tremorGate * dtSec * 30.0f;
    float tremorY = std::cos(tremorPhase_ * 1.37f) * cfg.tremorAmplitude * tremorGate * dtSec * 30.0f;

    // 3. 速度微幅波动与亚像素噪声
    std::uniform_real_distribution<float> varDist(-cfg.speedVariability, cfg.speedVariability);
    float varScale = 1.0f + varDist(rng_);

    float cmdX = rawDx * ramp * varScale + tremorX;
    float cmdY = rawDy * ramp * varScale + tremorY;

    // 4. 二阶临界阻尼平滑速度场
    const float alpha = 1.0f - std::exp(-dtSec / 0.018f);
    springVelX_ += (cmdX - springVelX_) * alpha;
    springVelY_ += (cmdY - springVelY_) * alpha;

    // 5. 亚像素残差累加器（保证极慢移动时不丢步）
    std::uniform_real_distribution<float> fbmDist(-cfg.fbmAmplitude, cfg.fbmAmplitude);
    residualX_ += springVelX_ + fbmDist(rng_) * 0.2f;
    residualY_ += springVelY_ + fbmDist(rng_) * 0.2f;

    outStepX = static_cast<int>(std::trunc(residualX_));
    outStepY = static_cast<int>(std::trunc(residualY_));
    residualX_ -= static_cast<float>(outStepX);
    residualY_ -= static_cast<float>(outStepY);
}

} // namespace star::features
