#pragma once

#include "config/app_config.hpp"
#include "core/cr3_resolver.hpp"
#include "game/math_types.hpp"
#include "game/world_snapshot.hpp"

namespace star::features {

/**
 * @brief ESP 渲染器（基于 ImGui BackgroundDrawList）
 *
 * 负责在透明置顶窗口上绘制：
 *   - 2D 矩形框 / 四角框（优先根据 20 关节骨骼极值包络计算，自动贴合蹲/站/跑姿态）
 *   - 17/19 段骨骼连线 + 头部圆圈
 *   - 血量条（左）与护盾条（右/外侧）
 *   - 距离、队伍编号、实体模型名、准星射线
 *   - 屏幕准星、自瞄 FOV 圆圈与实时状态 HUD
 */
class EspRenderer {
public:
    static void render(const game::WorldSnapshot* snap,
                       const game::Matrix4x4& viewMatrix,
                       const config::AppConfig& cfg,
                       const core::Cr3Diagnostics& cr3Diag,
                       float screenW,
                       float screenH,
                       float overlayFps,
                       bool menuOpen);
};

} // namespace star::features
