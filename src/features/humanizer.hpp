#pragma once

#include "config/app_config.hpp"
#include <random>

namespace star::features {

/**
 * @brief 仿生人类化游标整形器
 *
 * 将理想跟枪位移改造为具有生物力学特征的自然鼠标轨迹：
 *   - 切换目标后的反应延迟渐变 (Reaction Ramp)；
 *   - 8~12 Hz 生理性手抖叠加；
 *   - 二阶临界阻尼弹簧过滤；
 *   - 亚像素残差累加器（避免整数取整丢失微步）。
 */
class Humanizer {
public:
    Humanizer();

    void reset();

    /// 输入理想位移 (rawDx, rawDy)，输出取整后的像素步进 (outStepX, outStepY)
    void process(float rawDx,
                 float rawDy,
                 float dtSec,
                 bool targetChanged,
                 const config::HumanizerConfig& cfg,
                 int& outStepX,
                 int& outStepY);

private:
    std::mt19937 rng_;
    float reactionTimer_ = 0.0f;
    float tremorPhase_ = 0.0f;
    float springVelX_ = 0.0f;
    float springVelY_ = 0.0f;
    float residualX_ = 0.0f;
    float residualY_ = 0.0f;
};

} // namespace star::features
