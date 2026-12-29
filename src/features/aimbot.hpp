#pragma once

#include "config/app_config.hpp"
#include "features/humanizer.hpp"
#include "game/math_types.hpp"
#include "game/world_snapshot.hpp"
#include "input/star_mouse.hpp"
#include <chrono>

namespace star::features {

/**
 * @brief 基于骨骼关节与 Star-HV xHCI 物理鼠注入的自瞄控制器
 */
class Aimbot {
public:
    Aimbot() = default;

    /// 单步执行自瞄评估与物理鼠移动（通常在独立高频线程 ~250Hz 调用）
    void tick(const game::WorldSnapshot* snap,
              const game::Matrix4x4& viewMatrix,
              const config::AppConfig& cfg,
              input::StarMouse& mouse,
              float screenW,
              float screenH);

    int lockedTargetId() const { return lastTargetId_; }

private:
    Humanizer humanizer_;
    int lastTargetId_ = -1;
    float satisficingPhase_ = 0.0f;
    std::chrono::steady_clock::time_point lastTickTime_{};
};

} // namespace star::features
