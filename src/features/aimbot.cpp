#include "features/aimbot.hpp"
#include "features/aim_curves.hpp"
#include "game/ballistics.hpp"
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

game::Vec3 chooseGrenadeImpactPoint(const game::EntityState& ent, game::GrenadeKind kind) {
    if (kind == game::GrenadeKind::Frag) {
        if (ent.hasSkeleton && ent.jointValid[game::JOINT_CHEST_UPPER]) {
            return ent.joints[game::JOINT_CHEST_UPPER];
        }
        return ent.position + game::Vec3{0.0f, 0.0f, 52.0f};
    }
    if (kind == game::GrenadeKind::ArcStar) {
        if (ent.hasSkeleton && ent.jointValid[game::JOINT_CHEST_MID]) {
            return ent.joints[game::JOINT_CHEST_MID];
        }
        return ent.position + game::Vec3{0.0f, 0.0f, 36.0f};
    }
    // Thermite：贴近地面/脚下掩体缘灼烧
    return ent.position + game::Vec3{0.0f, 0.0f, 6.0f};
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

    if (!snap || !snap->inGame || !viewMatrix.valid) {
        if (lastTargetId_ != -1) {
            lastTargetId_ = -1;
            humanizer_.reset();
        }
        return;
    }

    const float cx = screenW * 0.5f;
    const float cy = screenH * 0.5f;
    const bool holdingGrenade = snap->local.valid && snap->local.weapon.isGrenade();

    // ---- 模式 1：手持投掷物时的 Sky-Nade 高抛辅助 ----
    if (holdingGrenade) {
        if (!cfg.aimbot.skynadeEnabled || !cfg.aimbot.skynadeAimAssist ||
            !input::HotkeyManager::isDown(cfg.aimbot.skynadeAimKey)) {
            if (lastTargetId_ != -1) {
                lastTargetId_ = -1;
                humanizer_.reset();
            }
            return;
        }

        int bestId = -1;
        float bestAng = (std::max)(cfg.aimbot.fovDegrees, 35.0f);
        game::SkynadeSolution bestSol{};

        const float maxGrenadeM = (std::min)(cfg.aimbot.maxDistance, 140.0f);
        for (const auto& ent : snap->entities) {
            if (!ent.isAlive() || ent.isLocal) continue;
            if (cfg.aimbot.ignoreKnocked && ent.isKnocked()) continue;
            if (!cfg.system.includeTeammates && ent.team == snap->local.team) continue;

            float distM = game::unitsToMeters(ent.position.distanceTo(snap->local.position));
            if (distM > maxGrenadeM) continue;

            game::Vec3 impactAnchor = chooseGrenadeImpactPoint(ent, snap->local.weapon.grenadeKind);
            game::Vec2 refPt = game::worldToScreen(impactAnchor, viewMatrix, screenW, screenH);
            if (!refPt.visible) continue;

            float ang = game::screenAngleFromCrosshair(refPt, screenW, screenH);
            if (ang >= bestAng) continue;

            auto sol = game::SkynadeSolver::solve(
                snap->local.cameraOrigin,
                snap->local.velocity,
                impactAnchor,
                ent.velocity,
                snap->local.weapon,
                cfg.aimbot.skynadePreferHighLob
            );
            if (!sol.valid) continue;

            bestAng = ang;
            bestId  = ent.id;
            bestSol = sol;
        }

        if (bestId == -1 || !bestSol.valid) {
            if (lastTargetId_ != -1) {
                lastTargetId_ = -1;
                humanizer_.reset();
            }
            return;
        }

        bool targetChanged = (bestId != lastTargetId_);
        lastTargetId_ = bestId;

        float dx = 0.0f, dy = 0.0f;
        game::Vec2 skyPt = game::worldToScreen(bestSol.aimWorldPoint, viewMatrix, screenW, screenH);
        const bool w2sInWindow = skyPt.visible &&
                                 std::fabs(skyPt.x - cx) < screenW * 0.45f &&
                                 std::fabs(skyPt.y - cy) < screenH * 0.45f;
        if (w2sInWindow) {
            dx = skyPt.x - cx;
            dy = skyPt.y - cy;
        } else {
            // 当高抛角超过当前相机视野顶边时，利用 viewAngles 差值平稳仰角拉枪，进入视野后再切回精准 W2S 闭环
            const float pxPerDeg = (screenW > 1.0f) ? (screenW / 110.0f) : 16.0f;
            const float dYaw   = game::shortestAngleDiffDeg(bestSol.viewYawDeg, snap->local.viewAngles.y);
            const float dPitch = bestSol.viewPitchDeg - snap->local.viewAngles.x;
            dx = -dYaw * pxPerDeg;
            dy =  dPitch * pxPerDeg;
        }

        float distPx = std::hypot(dx, dy);
        float gain = AimCurves::computeGain(distPx, (std::max)(2.5f, cfg.aimbot.smooth * 0.85f));
        if (gain <= 0.0f) return;

        float rawMoveX = dx * gain;
        float rawMoveY = dy * gain;
        float maxStep = (std::max)(cfg.aimbot.maxStepPx, 36.0f);
        float moveMag = std::hypot(rawMoveX, rawMoveY);
        if (moveMag > maxStep && moveMag > 1e-4f) {
            float k = maxStep / moveMag;
            rawMoveX *= k;
            rawMoveY *= k;
        }

        int stepX = 0, stepY = 0;
        humanizer_.process(rawMoveX, rawMoveY, dtSec, targetChanged, cfg.humanizer, stepX, stepY);
        if (stepX != 0 || stepY != 0) {
            mouse.moveRelative(stepX, stepY, !cfg.aimbot.useHardwareMouse || !mouse.info().ready);
        }
        return;
    }

    // ---- 模式 2：枪械精准弹道预判自瞄 ----
    if (!cfg.aimbot.enabled ||
        (snap->local.valid && snap->local.weapon.isMelee) ||
        !input::HotkeyManager::isDown(cfg.aimbot.aimKey)) {
        if (lastTargetId_ != -1) {
            lastTargetId_ = -1;
            humanizer_.reset();
        }
        return;
    }

    const int jointSlot = mapAimBoneSlot(cfg.aimbot.targetBone);
    int bestId = -1;
    float bestAng = cfg.aimbot.fovDegrees;
    game::Vec2 bestPt{};

    const bool useLiveWeapon = cfg.aimbot.autoWeaponBallistics &&
                               snap->local.valid &&
                               snap->local.weapon.isFirearm();
    const float activeSpeed = useLiveWeapon ? snap->local.weapon.projectileSpeed : cfg.aimbot.projectileSpeed;
    const float activeGrav  = useLiveWeapon ? snap->local.weapon.effectiveGravity() : game::kDefaultSvGravity;
    const float activePitchOff = useLiveWeapon ? snap->local.weapon.launchPitchOffset : 0.0f;

    for (const auto& ent : snap->entities) {
        if (!ent.isAlive() || ent.isLocal) continue;
        if (cfg.aimbot.ignoreKnocked && ent.isKnocked()) continue;
        if (!cfg.system.includeTeammates && snap->local.valid && ent.team == snap->local.team) continue;

        float distUnits = snap->local.valid ? ent.position.distanceTo(snap->local.position) : 1000.0f;
        float distM = game::unitsToMeters(distUnits);
        if (distM > cfg.aimbot.maxDistance) continue;

        game::Vec3 targetPos = (ent.hasSkeleton && ent.jointValid[jointSlot])
                                   ? ent.joints[jointSlot]
                                   : (ent.position + game::Vec3{0.0f, 0.0f, 60.0f});

        if (cfg.aimbot.predictVelocity && activeSpeed > 500.0f && snap->local.valid) {
            auto sol = game::BallisticSolver::solveShot(
                snap->local.cameraOrigin,
                targetPos,
                ent.velocity,
                activeSpeed,
                activeGrav,
                activePitchOff
            );
            if (sol.valid) {
                targetPos = sol.aimWorldPoint;
            }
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
