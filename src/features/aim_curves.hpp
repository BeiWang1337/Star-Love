#pragma once

#include "config/app_config.hpp"

namespace star::features {

/**
 * @brief 自瞄响应曲线与满意度势能场
 *
 * - smootherstep / smoothstep：近准星平滑减阻，中远距线性跟枪；
 * - applySatisficingBias：在目标包围盒内部引入慢速 Perlin 呼吸偏置，
 *   避免准星死锁在绝对中心像素形成机械对称特征。
 */
namespace AimCurves {
    float smoothstep(float edge0, float edge1, float x);
    float smootherstep(float edge0, float edge1, float x);
    float perlin1D(float x);

    float computeGain(float distPx, float smooth);
    void applySatisficingBias(float& targetDx,
                              float& targetDy,
                              float phase,
                              const config::HumanizerConfig& cfg);
} // namespace AimCurves

} // namespace star::features
