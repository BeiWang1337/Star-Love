#pragma once

#include "config/app_config.hpp"
#include "game/math_types.hpp"
#include "game/world_snapshot.hpp"
#include "input/star_mouse.hpp"
#include <chrono>

namespace star::features {

/**
 * @brief 骨骼线段自动扳机（基于二维点到骨骼线段距离判定 + xHCI 硬件左键点击）
 */
class Triggerbot {
public:
    Triggerbot() = default;

    void tick(const game::WorldSnapshot* snap,
              const game::Matrix4x4& viewMatrix,
              const config::AppConfig& cfg,
              input::StarMouse& mouse,
              float screenW,
              float screenH);

private:
    bool inCrosshair_ = false;
    std::chrono::steady_clock::time_point acquiredAt_{};
    std::chrono::steady_clock::time_point lastShotAt_{};
};

} // namespace star::features
