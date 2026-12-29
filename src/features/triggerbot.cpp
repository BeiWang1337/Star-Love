#include "features/triggerbot.hpp"
#include "input/hotkey_manager.hpp"
#include <algorithm>
#include <array>

namespace star::features {

void Triggerbot::tick(const game::WorldSnapshot* snap,
                      const game::Matrix4x4& viewMatrix,
                      const config::AppConfig& cfg,
                      input::StarMouse& mouse,
                      float screenW,
                      float screenH) {
    if (!cfg.trigger.enabled || !snap || !snap->inGame || !viewMatrix.valid ||
        !input::HotkeyManager::isDown(cfg.trigger.triggerKey)) {
        inCrosshair_ = false;
        return;
    }

    const float cx = screenW * 0.5f;
    const float cy = screenH * 0.5f;
    bool hit = false;

    for (const auto& ent : snap->entities) {
        if (!ent.isAlive() || ent.isLocal || !ent.hasSkeleton) continue;
        if (!cfg.system.includeTeammates && snap->local.valid && ent.team == snap->local.team) continue;

        if (snap->local.valid) {
            float distM = game::unitsToMeters(ent.position.distanceTo(snap->local.position));
            if (distM > cfg.trigger.maxDistance) continue;
        }

        std::array<game::Vec2, game::kJointCount> pts{};
        for (int j = 0; j < game::kJointCount; ++j) {
            if (!ent.jointValid[j]) continue;
            pts[j] = game::worldToScreen(ent.joints[j], viewMatrix, screenW, screenH);
        }

        // 检测屏幕中心是否落在躯干/四肢任意一段骨骼线段阈值内
        for (int l = 0; l < game::kUcLinkCount; ++l) {
            int a = game::kSkeletonLinks[l][0];
            int b = game::kSkeletonLinks[l][1];
            if (!ent.jointValid[a] || !ent.jointValid[b] || !pts[a].visible || !pts[b].visible) continue;
            float d = game::pointToSegmentDist2D(cx, cy, pts[a].x, pts[a].y, pts[b].x, pts[b].y);
            if (d <= cfg.trigger.hitRadiusPx) {
                hit = true;
                break;
            }
        }
        if (hit) break;
    }

    auto now = std::chrono::steady_clock::now();
    if (!hit) {
        inCrosshair_ = false;
        return;
    }

    if (!inCrosshair_) {
        inCrosshair_ = true;
        acquiredAt_ = now;
    }

    auto heldMs = std::chrono::duration_cast<std::chrono::milliseconds>(now - acquiredAt_).count();
    auto cdMs   = std::chrono::duration_cast<std::chrono::milliseconds>(now - lastShotAt_).count();
    if (heldMs >= cfg.trigger.delayBeforeMs && cdMs >= cfg.trigger.cooldownMs) {
        lastShotAt_ = now;
        mouse.clickLeft(!cfg.trigger.useHardwareMouse || !mouse.info().ready);
    }
}

} // namespace star::features
