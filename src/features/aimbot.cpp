#include "features/aimbot.hpp"
#include "features/aim_curves.hpp"
#include "input/hotkey_manager.hpp"
#include <algorithm>
#include <cmath>

namespace star::features {

namespace {
int mapAimBoneSlot(int targetBoneSetting) {
    switch (targetBoneSetting) {
        case 0: return game::JOINT_HEAD;
        case 1: return game::JOINT_NECK;
        case 2: return game::JOINT_CHEST_UPPER;
        case 3: return game::JOINT_PELVIS;
        default: return game::JOINT_HEAD;
    }
}
} // namespace

void Aimbot::tick(const game::WorldSnapshot* snap,
                  const game::Matrix4x4& viewMatrix,
                  const config::AppConfig& cfg,
                  input::StarMouse& mouse,
                  float screenW,
                  float screenH) {
    auto now = std::chrono::steady_clock::now();
    float dtSec = 0.004f;
    if (lastTickTime_.time_since_epoch().count() != 0) {
        dtSec = std::clamp(std::chrono::duration<float>(now - lastTickTime_).count(), 0.0005f, 0.05f);
    }
    lastTickTime_ = now;
    satisficingPhase_ += dtSec * 0.5f;

    if (!cfg.aimbot.enabled || !snap || !snap->inGame || !viewMatrix.valid ||
        !input::HotkeyManager::isDown(cfg.aimbot.aimKey)) {
        if (lastTargetId_ != -1) {
            lastTargetId_ = -1;
            humanizer_.reset();
        }
        return;
    }

    const int jointSlot = mapAimBoneSlot(cfg.aimbot.targetBone);
    const float cx = screenW * 0.5f;
    const float cy = screenH * 0.5f;

    int bestId = -1;
    float bestAng = cfg.aimbot.fovDegrees;
    game::Vec2 bestPt{};

    for (const auto& ent : snap->entities) {
        if (!ent.isAlive() || ent.isLocal) continue;
        if (!cfg.system.includeTeammates && snap->local.valid && ent.team == snap->local.team) continue;

        float distUnits = snap->local.valid ? ent.position.distanceTo(snap->local.position) : 1000.0f;
        float distM = game::unitsToMeters(distUnits);
        if (distM > cfg.aimbot.maxDistance) continue;

        game::Vec3 targetPos = (ent.hasSkeleton && ent.jointValid[jointSlot])
                                   ? ent.joints[jointSlot]
                                   : (ent.position + game::Vec3{0.0f, 0.0f, 60.0f});

        // 弹道速度前向预测（仅在启用且目标速度有效时）
        if (cfg.aimbot.predictVelocity && cfg.aimbot.projectileSpeed > 1000.0f && snap->local.valid) {
            float flightSec = distUnits / cfg.aimbot.projectileSpeed;
            targetPos = targetPos + ent.velocity * flightSec;
        }

        game::Vec2 pt = game::worldToScreen(targetPos, viewMatrix, screenW, screenH);
        if (!pt.visible) continue;

        float ang = game::screenAngleFromCrosshair(pt, screenW, screenH);
        if (ang < bestAng) {
            bestAng = ang;
            bestId = ent.id;
            bestPt = pt;
        }
    }

    if (bestId == -1) {
        if (lastTargetId_ != -1) {
            lastTargetId_ = -1;
            humanizer_.reset();
        }
        return;
    }

    bool targetChanged = (bestId != lastTargetId_);
    lastTargetId_ = bestId;

    float dx = bestPt.x - cx;
    float dy = bestPt.y - cy;
    AimCurves::applySatisficingBias(dx, dy, satisficingPhase_, cfg.humanizer);

    float distPx = std::hypot(dx, dy);
    float gain = AimCurves::computeGain(distPx, cfg.aimbot.smooth);
    if (gain <= 0.0f) return;

    float rawMoveX = dx * gain;
    float rawMoveY = dy * gain;

    // 限制单步最大像素位移
    float moveMag = std::hypot(rawMoveX, rawMoveY);
    if (moveMag > cfg.aimbot.maxStepPx && moveMag > 1e-4f) {
        float k = cfg.aimbot.maxStepPx / moveMag;
        rawMoveX *= k;
        rawMoveY *= k;
    }

    int stepX = 0, stepY = 0;
    humanizer_.process(rawMoveX, rawMoveY, dtSec, targetChanged, cfg.humanizer, stepX, stepY);

    if (stepX != 0 || stepY != 0) {
        mouse.moveRelative(stepX, stepY, !cfg.aimbot.useHardwareMouse || !mouse.info().ready);
    }
}

} // namespace star::features
