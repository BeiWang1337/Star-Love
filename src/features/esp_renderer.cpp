#include "features/esp_renderer.hpp"
#include "game/ballistics.hpp"
#include "imgui.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace star::features {

namespace {
ImU32 toImColor(const std::array<float, 4>& rgba, float alphaScale = 1.0f) {
    return IM_COL32(
        static_cast<int>(std::clamp(rgba[0], 0.0f, 1.0f) * 255.0f),
        static_cast<int>(std::clamp(rgba[1], 0.0f, 1.0f) * 255.0f),
        static_cast<int>(std::clamp(rgba[2], 0.0f, 1.0f) * 255.0f),
        static_cast<int>(std::clamp(rgba[3] * alphaScale, 0.0f, 1.0f) * 255.0f)
    );
}

void drawCornerBox(ImDrawList* dl, float x, float y, float w, float h, ImU32 col, float thick) {
    float lw = (std::min)(w * 0.28f, 18.0f);
    float lh = (std::min)(h * 0.24f, 18.0f);
    float r = x + w;
    float b = y + h;

    // 左上
    dl->AddLine({x, y}, {x + lw, y}, col, thick);
    dl->AddLine({x, y}, {x, y + lh}, col, thick);
    // 右上
    dl->AddLine({r, y}, {r - lw, y}, col, thick);
    dl->AddLine({r, y}, {r, y + lh}, col, thick);
    // 左下
    dl->AddLine({x, b}, {x + lw, b}, col, thick);
    dl->AddLine({x, b}, {x, b - lh}, col, thick);
    // 右下
    dl->AddLine({r, b}, {r - lw, b}, col, thick);
    dl->AddLine({r, b}, {r, b - lh}, col, thick);
}

const char* shortModelName(const std::string& path) {
    size_t slash = path.find_last_of("/\\");
    return (slash == std::string::npos) ? path.c_str() : path.c_str() + slash + 1;
}

int mapBoneSettingToSlot(int targetBoneSetting) {
    switch (targetBoneSetting) {
        case 0: return game::JOINT_HEAD;
        case 1: return game::JOINT_NECK;
        case 2: return game::JOINT_CHEST_UPPER;
        case 3: return game::JOINT_PELVIS;
        default: return game::JOINT_HEAD;
    }
}

game::Vec3 chooseGrenadeTargetAnchor(const game::EntityState& ent, game::GrenadeKind kind) {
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
    return ent.position + game::Vec3{0.0f, 0.0f, 6.0f};
}

ImU32 skynadeThemeColor(game::GrenadeKind kind, uint8_t alpha = 255) {
    switch (kind) {
        case game::GrenadeKind::Frag:     return IM_COL32(255, 182, 58, alpha);  // 琥珀金
        case game::GrenadeKind::ArcStar:  return IM_COL32(56, 218, 255, alpha);  // 电弧青
        case game::GrenadeKind::Thermite: return IM_COL32(255, 96, 62, alpha);   // 铝热炽红
        default:                          return IM_COL32(180, 220, 255, alpha);
    }
}
} // namespace

void EspRenderer::render(const game::WorldSnapshot* snap,
                         const game::Matrix4x4& viewMatrix,
                         const config::AppConfig& cfg,
                         const core::Cr3Diagnostics& cr3Diag,
                         float screenW,
                         float screenH,
                         float overlayFps,
                         bool menuOpen) {
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    if (!dl) return;

    // ---- 1. 左上角战术玻璃状态胶囊 HUD ----
    if (cfg.esp.showHud) {
        char hud[256];
        std::snprintf(
            hud, sizeof(hud),
            "STAR-LOVE  |  %.0f FPS  |  %.2fms  |  %s  |  %s 0x%llX  |  目标 %zu  |  [INS] %s",
            overlayFps,
            snap ? snap->scanMs : 0.0,
            (snap && !snap->levelName.empty()) ? snap->levelName.c_str() : "-",
            cr3Diag.usingShadowCr3 ? "ShadowCR3" : "CR3",
            static_cast<unsigned long long>(cr3Diag.activeCr3),
            snap ? snap->entities.size() : 0ULL,
            menuOpen ? "菜单已开启" : "打开菜单"
        );
        const float boxW = ImGui::CalcTextSize(hud).x + 34.0f;
        const ImVec2 hMin{14.0f, 12.0f};
        const ImVec2 hMax{14.0f + boxW, 38.0f};
        dl->AddRectFilled(hMin, hMax, IM_COL32(14, 17, 25, 210), 8.0f);
        dl->AddRect(hMin, hMax, IM_COL32(110, 140, 255, 130), 8.0f, 0, 1.0f);
        const ImU32 dotCol = (snap && snap->inGame)
                                 ? IM_COL32(56, 217, 150, 255)
                                 : IM_COL32(73, 198, 255, 255);
        dl->AddCircleFilled({hMin.x + 13.0f, hMin.y + 13.0f}, 3.5f, dotCol, 12);
        dl->AddText({hMin.x + 24.0f, hMin.y + 5.0f}, IM_COL32(236, 241, 250, 248), hud);

        // 1b. 当前手持武器/投掷物动态弹道徽章
        if (cfg.esp.showWeaponHud && snap && snap->local.valid && snap->local.weapon.valid) {
            const auto& wb = snap->local.weapon;
            char wepHud[160]{};
            ImU32 wepAccent = IM_COL32(95, 185, 255, 255);
            if (wb.isGrenade()) {
                wepAccent = skynadeThemeColor(wb.grenadeKind, 255);
                std::snprintf(
                    wepHud, sizeof(wepHud),
                    "%s  %s  |  初速 %.0f u/s  |  仰角偏置 +%.0f°  |  重力 %.2fx%s",
                    cfg.aimbot.skynadePreferHighLob ? "高抛雷 SKY-NADE" : "直投雷 DIRECT",
                    wb.displayName.c_str(),
                    wb.projectileSpeed,
                    wb.launchPitchOffset,
                    wb.gravityScale,
                    (wb.fuseTime > 0.1f) ? "  |  引信 3.5s" : ""
                );
            } else if (wb.isMelee) {
                wepAccent = IM_COL32(150, 162, 180, 255);
                std::snprintf(wepHud, sizeof(wepHud), "手持: %s (近战/空手)", wb.displayName.c_str());
            } else if (wb.projectileSpeed > 100.0f) {
                std::snprintf(
                    wepHud, sizeof(wepHud),
                    "弹道: %s  |  %s%.0f u/s  |  重力 %.2fx",
                    wb.displayName.c_str(),
                    cfg.aimbot.autoWeaponBallistics ? "实读 " : "手动 ",
                    cfg.aimbot.autoWeaponBallistics ? wb.projectileSpeed : cfg.aimbot.projectileSpeed,
                    wb.gravityScale
                );
            }

            if (wepHud[0] != '\0') {
                const float wBoxW = ImGui::CalcTextSize(wepHud).x + 30.0f;
                const ImVec2 wMin{14.0f, 43.0f};
                const ImVec2 wMax{14.0f + wBoxW, 66.0f};
                dl->AddRectFilled(wMin, wMax, IM_COL32(14, 17, 25, 200), 6.0f);
                dl->AddRect(wMin, wMax, (wepAccent & 0x00FFFFFFu) | 0x70000000u, 6.0f, 0, 1.0f);
                dl->AddCircleFilled({wMin.x + 11.0f, wMin.y + 11.5f}, 3.0f, wepAccent, 10);
                dl->AddText({wMin.x + 20.0f, wMin.y + 4.0f}, IM_COL32(236, 241, 250, 245), wepHud);
            }
        }
    }

    // ---- 2. 准星与 FOV 圆 ----
    const float cx = screenW * 0.5f;
    const float cy = screenH * 0.5f;
    if (cfg.esp.showCrosshair) {
        dl->AddLine({cx - 6.0f, cy}, {cx + 6.0f, cy}, IM_COL32(255, 255, 255, 175), 1.2f);
        dl->AddLine({cx, cy - 6.0f}, {cx, cy + 6.0f}, IM_COL32(255, 255, 255, 175), 1.2f);
    }
    if (cfg.esp.showFovCircle && cfg.aimbot.enabled) {
        float fovRadiusPx = (cfg.aimbot.fovDegrees / 110.0f) * screenW;
        dl->AddCircle({cx, cy}, fovRadiusPx, IM_COL32(95, 185, 255, 130), 64, 1.2f);
    }

    if (!cfg.esp.enabled || !snap || !snap->inGame || !viewMatrix.valid) return;

    // ---- 3. 实体透视循环 ----
    for (const auto& ent : snap->entities) {
        if (!ent.isAlive()) continue;

        float distM = 0.0f;
        if (snap->local.valid) {
            distM = game::unitsToMeters(ent.position.distanceTo(snap->local.position));
            if (distM < 0.8f || distM > cfg.esp.maxDistance) continue;
        }

        // 投影 20 关节骨骼（用于绘制骨架及精确计算 2D 包围盒）
        std::array<game::Vec2, game::kJointCount> pts{};
        bool anyVisible = false;
        float minX = 1e9f, minY = 1e9f, maxX = -1e9f, maxY = -1e9f;

        if (ent.hasSkeleton) {
            for (int j = 0; j < game::kJointCount; ++j) {
                if (!ent.jointValid[j]) continue;
                if (!cfg.esp.includeFootLinks &&
                    (j == game::JOINT_L_BALL || j == game::JOINT_R_BALL)) {
                    continue;
                }
                pts[j] = game::worldToScreen(ent.joints[j], viewMatrix, screenW, screenH);
                if (pts[j].visible) {
                    anyVisible = true;
                    minX = (std::min)(minX, pts[j].x);
                    minY = (std::min)(minY, pts[j].y);
                    maxX = (std::max)(maxX, pts[j].x);
                    maxY = (std::max)(maxY, pts[j].y);
                }
            }
        }

        // 无骨骼时退化使用脚底+72u头顶估算包围盒
        game::Vec2 foot2D = game::worldToScreen(ent.position, viewMatrix, screenW, screenH);
        game::Vec2 headEst2D = game::worldToScreen(ent.position + game::Vec3{0.0f, 0.0f, 72.0f},
                                                   viewMatrix, screenW, screenH);
        if (!anyVisible && (!foot2D.visible || !headEst2D.visible)) continue;

        float boxX, boxY, boxW, boxH;
        if (anyVisible && (maxY - minY) > 6.0f) {
            float h = maxY - minY;
            float padX = (std::max)(6.0f, h * 0.14f);
            float padY = (std::max)(4.0f, h * 0.08f);
            boxX = minX - padX;
            boxY = minY - padY;
            boxW = (maxX - minX) + padX * 2.0f;
            boxH = h + padY * 2.0f;
            if (boxW < h * 0.38f) {
                float extra = (h * 0.38f - boxW) * 0.5f;
                boxX -= extra;
                boxW = h * 0.38f;
            }
        } else {
            boxH = std::fabs(foot2D.y - headEst2D.y);
            if (boxH < 4.0f) continue;
            boxW = boxH * 0.45f;
            boxX = headEst2D.x - boxW * 0.5f;
            boxY = headEst2D.y;
        }

        // 视口裁剪
        if (boxX + boxW < -60.0f || boxX > screenW + 60.0f ||
            boxY + boxH < -60.0f || boxY > screenH + 60.0f) {
            continue;
        }

        bool isTeammate = (snap->local.valid && ent.team == snap->local.team);
        float distFade = std::clamp(1.0f - (distM / cfg.esp.maxDistance) * 0.45f, 0.45f, 1.0f);
        ImU32 mainCol = isTeammate
                            ? toImColor(cfg.esp.teamColor, distFade)
                            : (ent.isDummy ? toImColor(cfg.esp.dummyColor, distFade)
                                           : toImColor(cfg.esp.enemyColor, distFade));
        ImU32 skelCol = toImColor(cfg.esp.skeletonColor, distFade);

        // 3.1 骨骼连线与头部圆
        if (cfg.esp.showSkeleton && ent.hasSkeleton) {
            int linkCount = cfg.esp.includeFootLinks ? game::kFullLinkCount : game::kUcLinkCount;
            for (int l = 0; l < linkCount; ++l) {
                int a = game::kSkeletonLinks[l][0];
                int b = game::kSkeletonLinks[l][1];
                if (ent.jointValid[a] && ent.jointValid[b] && pts[a].visible && pts[b].visible) {
                    dl->AddLine({pts[a].x, pts[a].y}, {pts[b].x, pts[b].y},
                                skelCol, cfg.esp.skeletonThickness);
                }
            }
            if (cfg.esp.showHeadCircle &&
                ent.jointValid[game::JOINT_HEAD] && ent.jointValid[game::JOINT_NECK] &&
                pts[game::JOINT_HEAD].visible && pts[game::JOINT_NECK].visible) {
                float neckLen = std::hypot(pts[game::JOINT_HEAD].x - pts[game::JOINT_NECK].x,
                                           pts[game::JOINT_HEAD].y - pts[game::JOINT_NECK].y);
                float rHead = std::clamp(neckLen * 0.9f, 3.0f, 18.0f);
                dl->AddCircle({pts[game::JOINT_HEAD].x, pts[game::JOINT_HEAD].y},
                              rHead, skelCol, 16, cfg.esp.skeletonThickness);
            }
        }

        // 3.2 2D 方框 / 四角框
        if (cfg.esp.showBoxes) {
            if (cfg.esp.cornerBox) {
                drawCornerBox(dl, boxX, boxY, boxW, boxH, mainCol, cfg.esp.boxThickness);
            } else {
                dl->AddRect({boxX, boxY}, {boxX + boxW, boxY + boxH},
                            mainCol, 0.0f, 0, cfg.esp.boxThickness);
            }
        }

        // 3.3 血量条（左侧）与护盾条（右侧）
        if (cfg.esp.showHealthBar) {
            float hpRatio = std::clamp(static_cast<float>(ent.health) / 100.0f, 0.0f, 1.0f);
            float barX = boxX - 5.0f;
            dl->AddRectFilled({barX - 1.0f, boxY - 1.0f}, {barX + 3.0f, boxY + boxH + 1.0f},
                              IM_COL32(0, 0, 0, 170));
            ImU32 hpCol = IM_COL32(
                static_cast<int>((1.0f - hpRatio) * 255.0f),
                static_cast<int>(hpRatio * 235.0f),
                60, 240);
            dl->AddRectFilled({barX, boxY + boxH * (1.0f - hpRatio)},
                              {barX + 2.0f, boxY + boxH}, hpCol);
        }

        if (cfg.esp.showShieldBar && ent.shieldMax > 0) {
            float shRatio = std::clamp(
                static_cast<float>(ent.shield) / static_cast<float>(ent.shieldMax), 0.0f, 1.0f);
            float barX = boxX + boxW + 3.0f;
            dl->AddRectFilled({barX - 1.0f, boxY - 1.0f}, {barX + 3.0f, boxY + boxH + 1.0f},
                              IM_COL32(0, 0, 0, 170));
            ImU32 shCol = (ent.shieldMax >= 125) ? IM_COL32(255, 65, 65, 240)
                        : (ent.shieldMax >= 100) ? IM_COL32(185, 85, 255, 240)
                        : (ent.shieldMax >= 75)  ? IM_COL32(75, 165, 255, 240)
                                                 : IM_COL32(220, 220, 220, 240);
            dl->AddRectFilled({barX, boxY + boxH * (1.0f - shRatio)},
                              {barX + 2.0f, boxY + boxH}, shCol);
        }

        // 3.4 顶部/底部文本标注（队号、距离、倒地标识、模型名）
        float textY = boxY - 15.0f;
        if (cfg.esp.showTeamInfo || cfg.esp.showDistance || ent.isKnocked()) {
            char label[112]{};
            const char* knockTag = ent.isKnocked() ? " [倒地]" : "";
            if (cfg.esp.showTeamInfo && cfg.esp.showDistance) {
                std::snprintf(label, sizeof(label), "%sT%d  %.0fm%s",
                              ent.isDummy ? "[BOT] " : "", ent.team, distM, knockTag);
            } else if (cfg.esp.showTeamInfo) {
                std::snprintf(label, sizeof(label), "%sT%d%s",
                              ent.isDummy ? "[BOT] " : "", ent.team, knockTag);
            } else {
                std::snprintf(label, sizeof(label), "%.0fm%s", distM, knockTag);
            }
            ImU32 labelCol = ent.isKnocked() ? IM_COL32(255, 200, 90, 240)
                                             : IM_COL32(245, 248, 255, 240);
            dl->AddText({boxX + 1.0f, textY + 1.0f}, IM_COL32(0, 0, 0, 210), label);
            dl->AddText({boxX, textY}, labelCol, label);
        }

        if (cfg.esp.showModelName && !ent.modelName.empty()) {
            const char* mname = shortModelName(ent.modelName);
            dl->AddText({boxX, boxY + boxH + 3.0f}, IM_COL32(185, 200, 220, 220), mname);
        }

        if (cfg.esp.showSnaplines && foot2D.visible) {
            dl->AddLine({cx, screenH}, {foot2D.x, foot2D.y}, mainCol, 1.0f);
        }
    }

    // ---- 4. 枪械动态预判提前点指示器（针对准星附近最佳目标）----
    if (cfg.esp.showPredictionPoint && cfg.aimbot.predictVelocity &&
        snap->local.valid && !snap->local.weapon.isGrenade() && !snap->local.weapon.isMelee) {
        const bool useLiveWep = cfg.aimbot.autoWeaponBallistics && snap->local.weapon.isFirearm();
        const float activeSpeed = useLiveWep ? snap->local.weapon.projectileSpeed : cfg.aimbot.projectileSpeed;
        const float activeGrav  = useLiveWep ? snap->local.weapon.effectiveGravity() : game::kDefaultSvGravity;
        const float activePitchOff = useLiveWep ? snap->local.weapon.launchPitchOffset : 0.0f;

        if (activeSpeed > 500.0f) {
            const int jointSlot = mapBoneSettingToSlot(cfg.aimbot.targetBone);
            const game::EntityState* bestEnt = nullptr;
            game::Vec3 bestBone{};
            float bestAng = (std::max)(cfg.aimbot.fovDegrees * 1.4f, 12.0f);

            for (const auto& ent : snap->entities) {
                if (!ent.isAlive() || ent.isLocal) continue;
                if (cfg.aimbot.ignoreKnocked && ent.isKnocked()) continue;
                if (!cfg.system.includeTeammates && ent.team == snap->local.team) continue;
                float distM = game::unitsToMeters(ent.position.distanceTo(snap->local.position));
                if (distM > cfg.aimbot.maxDistance) continue;

                game::Vec3 bone = (ent.hasSkeleton && ent.jointValid[jointSlot])
                                      ? ent.joints[jointSlot]
                                      : (ent.position + game::Vec3{0.0f, 0.0f, 60.0f});
                game::Vec2 b2d = game::worldToScreen(bone, viewMatrix, screenW, screenH);
                if (!b2d.visible) continue;
                float ang = game::screenAngleFromCrosshair(b2d, screenW, screenH);
                if (ang < bestAng) {
                    bestAng = ang;
                    bestEnt = &ent;
                    bestBone = bone;
                }
            }

            if (bestEnt) {
                auto sol = game::BallisticSolver::solveShot(
                    snap->local.cameraOrigin, bestBone, bestEnt->velocity,
                    activeSpeed, activeGrav, activePitchOff);
                if (sol.valid) {
                    game::Vec2 bone2D = game::worldToScreen(bestBone, viewMatrix, screenW, screenH);
                    game::Vec2 pred2D = game::worldToScreen(sol.aimWorldPoint, viewMatrix, screenW, screenH);
                    if (pred2D.visible &&
                        (!bone2D.visible || std::hypot(pred2D.x - bone2D.x, pred2D.y - bone2D.y) > 1.8f)) {
                        const ImU32 leadCol = IM_COL32(72, 232, 255, 225);
                        if (bone2D.visible) {
                            dl->AddLine({bone2D.x, bone2D.y}, {pred2D.x, pred2D.y},
                                        IM_COL32(72, 232, 255, 130), 1.1f);
                        }
                        dl->AddCircle({pred2D.x, pred2D.y}, 4.5f, IM_COL32(0, 0, 0, 190), 16, 2.2f);
                        dl->AddCircle({pred2D.x, pred2D.y}, 4.5f, leadCol, 16, 1.4f);
                        dl->AddCircleFilled({pred2D.x, pred2D.y}, 1.8f, leadCol, 10);
                    }
                }
            }
        }
    }

    // ---- 5. Sky-Nade 高抛雷抛物线、落点环与高抛准星圈渲染 ----
    if (cfg.esp.showSkynadeArc && cfg.aimbot.skynadeEnabled &&
        snap->local.valid && snap->local.weapon.isGrenade()) {
        const auto& wb = snap->local.weapon;
        const float maxGrenadeM = (std::min)(cfg.aimbot.maxDistance, 140.0f);

        const game::EntityState* bestTarget = nullptr;
        game::Vec3 bestImpact{};
        float bestAng = 45.0f;

        for (const auto& ent : snap->entities) {
            if (!ent.isAlive() || ent.isLocal) continue;
            if (cfg.aimbot.ignoreKnocked && ent.isKnocked()) continue;
            if (!cfg.system.includeTeammates && ent.team == snap->local.team) continue;

            float distM = game::unitsToMeters(ent.position.distanceTo(snap->local.position));
            if (distM < 1.5f || distM > maxGrenadeM) continue;

            game::Vec3 anchor = chooseGrenadeTargetAnchor(ent, wb.grenadeKind);
            game::Vec2 ref2D = game::worldToScreen(anchor, viewMatrix, screenW, screenH);
            if (!ref2D.visible) continue;

            float ang = game::screenAngleFromCrosshair(ref2D, screenW, screenH);
            if (ang < bestAng) {
                bestAng = ang;
                bestTarget = &ent;
                bestImpact = anchor;
            }
        }

        if (bestTarget) {
            auto sol = game::SkynadeSolver::solve(
                snap->local.cameraOrigin,
                snap->local.velocity,
                bestImpact,
                bestTarget->velocity,
                wb,
                cfg.aimbot.skynadePreferHighLob
            );

            const ImU32 arcCol   = skynadeThemeColor(wb.grenadeKind, 235);
            const ImU32 glowCol  = skynadeThemeColor(wb.grenadeKind, 75);

            if (sol.outOfRange) {
                game::Vec2 tgt2D = game::worldToScreen(bestImpact, viewMatrix, screenW, screenH);
                if (tgt2D.visible) {
                    char msg[80]{};
                    float distM = game::unitsToMeters(snap->local.cameraOrigin.distanceTo(bestImpact));
                    std::snprintf(msg, sizeof(msg), "超出投掷射程 (%.0fm / 最大 %.0fm)", distM, sol.maxRangeM);
                    dl->AddText({tgt2D.x - 70.0f, tgt2D.y - 24.0f}, IM_COL32(255, 110, 95, 240), msg);
                }
            } else if (sol.valid) {
                // 5.1 绘制 3D 抛物线弧（从第 2 段起避开贴脸近裁剪噪声）
                auto arcPts = game::SkynadeSolver::sampleArc(sol, wb.effectiveGravity(), 32);
                game::Vec2 prev2D{};
                bool hasPrev = false;
                for (size_t idx = 1; idx < arcPts.size(); ++idx) {
                    game::Vec2 cur2D = game::worldToScreen(arcPts[idx], viewMatrix, screenW, screenH);
                    if (hasPrev && cur2D.visible &&
                        std::hypot(cur2D.x - prev2D.x, cur2D.y - prev2D.y) < screenW * 0.9f) {
                        dl->AddLine({prev2D.x, prev2D.y}, {cur2D.x, cur2D.y}, glowCol, 5.0f);
                        dl->AddLine({prev2D.x, prev2D.y}, {cur2D.x, cur2D.y}, arcCol, 2.0f);
                    }
                    prev2D = cur2D;
                    hasPrev = cur2D.visible;
                }

                // 5.2 目标点 3D 爆炸半径贴地圈 + 准星落点十字
                constexpr int kRingSegs = 18;
                constexpr float kRingRadiusU = 85.0f; // ~2.1m 冲击核心提示圈
                game::Vec2 ringPrev{};
                bool ringPrevOk = false;
                for (int s = 0; s <= kRingSegs; ++s) {
                    float a = (6.2831853f * static_cast<float>(s)) / static_cast<float>(kRingSegs);
                    game::Vec3 wp{
                        sol.landingPos.x + std::cos(a) * kRingRadiusU,
                        sol.landingPos.y + std::sin(a) * kRingRadiusU,
                        sol.landingPos.z
                    };
                    game::Vec2 p2 = game::worldToScreen(wp, viewMatrix, screenW, screenH);
                    if (ringPrevOk && p2.visible &&
                        std::hypot(p2.x - ringPrev.x, p2.y - ringPrev.y) < screenW * 0.6f) {
                        dl->AddLine({ringPrev.x, ringPrev.y}, {p2.x, p2.y}, arcCol, 1.8f);
                    }
                    ringPrev = p2;
                    ringPrevOk = p2.visible;
                }

                // 5.3 高抛仰角准星圈 / 屏幕外仰角方向条
                game::Vec2 aim2D = game::worldToScreen(sol.aimWorldPoint, viewMatrix, screenW, screenH);
                const bool aimOnScreen = aim2D.visible &&
                                         aim2D.x > 20.0f && aim2D.x < screenW - 20.0f &&
                                         aim2D.y > 20.0f && aim2D.y < screenH - 20.0f;

                char skyTag[96]{};
                std::snprintf(
                    skyTag, sizeof(skyTag),
                    "%s %.1fs | 顶点 %.0fm%s",
                    sol.highLob ? "高抛" : "直投",
                    sol.flightTime,
                    sol.apexHeightM,
                    sol.exceedsFuse ? " [超引信]" : ""
                );

                if (aimOnScreen) {
                    dl->AddLine({cx, cy}, {aim2D.x, aim2D.y}, skynadeThemeColor(wb.grenadeKind, 110), 1.2f);
                    dl->AddCircle({aim2D.x, aim2D.y}, 13.0f, IM_COL32(0, 0, 0, 195), 24, 3.0f);
                    dl->AddCircle({aim2D.x, aim2D.y}, 13.0f, arcCol, 24, 1.8f);
                    dl->AddCircleFilled({aim2D.x, aim2D.y}, 3.0f, arcCol, 12);
                    dl->AddText({aim2D.x + 17.0f, aim2D.y - 7.0f}, IM_COL32(0, 0, 0, 210), skyTag);
                    dl->AddText({aim2D.x + 16.0f, aim2D.y - 8.0f}, arcCol, skyTag);
                } else {
                    const float pxPerDeg = (screenW > 1.0f) ? (screenW / 110.0f) : 16.0f;
                    const float dYaw = game::shortestAngleDiffDeg(sol.viewYawDeg, snap->local.viewAngles.y);
                    const float hintX = std::clamp(cx - dYaw * pxPerDeg, 150.0f, screenW - 150.0f);
                    const float elevDeg = -sol.viewPitchDeg;
                    char banner[128]{};
                    std::snprintf(banner, sizeof(banner), "▲ 抬枪至高抛点 (仰角 %.1f° | %s)", elevDeg, skyTag);
                    const float tw = ImGui::CalcTextSize(banner).x + 22.0f;
                    const ImVec2 bMin{hintX - tw * 0.5f, 44.0f};
                    const ImVec2 bMax{hintX + tw * 0.5f, 67.0f};
                    dl->AddRectFilled(bMin, bMax, IM_COL32(14, 17, 25, 220), 6.0f);
                    dl->AddRect(bMin, bMax, arcCol, 6.0f, 0, 1.2f);
                    dl->AddText({bMin.x + 11.0f, bMin.y + 4.0f}, arcCol, banner);
                }
            }
        }
    }
}

} // namespace star::features
