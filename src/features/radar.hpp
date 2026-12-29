#pragma once

#include "config/app_config.hpp"
#include "game/math_types.hpp"
#include "game/world_snapshot.hpp"

namespace star::features {

/**
 * @brief 2D 旋转小地图雷达（基于 ViewMatrix 自动对齐相机朝向）
 */
class RadarRenderer {
public:
    static void render(const game::WorldSnapshot* snap,
                       const game::Matrix4x4& viewMatrix,
                       config::RadarConfig& cfg);
};

} // namespace star::features
