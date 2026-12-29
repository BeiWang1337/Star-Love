#include "features/esp_renderer.hpp"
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

        // 3.4 顶部/底部文本标注（队号、距离、模型名）
        float textY = boxY - 15.0f;
        if (cfg.esp.showTeamInfo || cfg.esp.showDistance) {
            char label[96]{};
            if (cfg.esp.showTeamInfo && cfg.esp.showDistance) {
                std::snprintf(label, sizeof(label), "%sT%d  %.0fm",
                              ent.isDummy ? "[BOT] " : "", ent.team, distM);
            } else if (cfg.esp.showTeamInfo) {
                std::snprintf(label, sizeof(label), "%sT%d",
                              ent.isDummy ? "[BOT] " : "", ent.team);
            } else {
                std::snprintf(label, sizeof(label), "%.0fm", distM);
            }
            dl->AddText({boxX + 1.0f, textY + 1.0f}, IM_COL32(0, 0, 0, 210), label);
            dl->AddText({boxX, textY}, IM_COL32(245, 248, 255, 240), label);
        }

        if (cfg.esp.showModelName && !ent.modelName.empty()) {
            const char* mname = shortModelName(ent.modelName);
            dl->AddText({boxX, boxY + boxH + 3.0f}, IM_COL32(185, 200, 220, 220), mname);
        }

        if (cfg.esp.showSnaplines && foot2D.visible) {
            dl->AddLine({cx, screenH}, {foot2D.x, foot2D.y}, mainCol, 1.0f);
        }
    }
}

} // namespace star::features
