#include "features/radar.hpp"
#include "imgui.h"
#include <algorithm>
#include <cmath>

namespace star::features {

void RadarRenderer::render(const game::WorldSnapshot* snap,
                           const game::Matrix4x4& viewMatrix,
                           config::RadarConfig& cfg) {
    if (!cfg.enabled || !snap || !snap->inGame || !snap->local.valid || !viewMatrix.valid) {
        return;
    }

    ImGui::SetNextWindowPos({cfg.posX, cfg.posY}, ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize({cfg.size, cfg.size + 24.0f}, ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowBgAlpha(cfg.bgAlpha);

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoCollapse |
                             ImGuiWindowFlags_NoResize |
                             ImGuiWindowFlags_NoScrollbar;
    if (!ImGui::Begin("2D 雷达##StarRadar", &cfg.enabled, flags)) {
        ImGui::End();
        return;
    }

    ImVec2 curPos = ImGui::GetWindowPos();
    cfg.posX = curPos.x;
    cfg.posY = curPos.y;

    ImVec2 avail = ImGui::GetContentRegionAvail();
    ImVec2 origin = ImGui::GetCursorScreenPos();
    float side = (std::min)(avail.x, avail.y);
    ImVec2 center{origin.x + side * 0.5f, origin.y + side * 0.5f};
    float radius = side * 0.48f;

    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddCircleFilled(center, radius, IM_COL32(16, 20, 28, 220), 48);
    dl->AddCircle(center, radius, IM_COL32(85, 165, 255, 160), 48, 1.4f);
    dl->AddCircle(center, radius * 0.5f, IM_COL32(85, 165, 255, 60), 48, 1.0f);
    dl->AddLine({center.x - radius, center.y}, {center.x + radius, center.y}, IM_COL32(255, 255, 255, 35));
    dl->AddLine({center.x, center.y - radius}, {center.x, center.y + radius}, IM_COL32(255, 255, 255, 35));

    // 从 ViewMatrix 提取水平前向 (m[12], m[13]) 与右向 (m[0], m[1])
    float fx = viewMatrix[12], fy = viewMatrix[13];
    float fLen = std::hypot(fx, fy);
    if (fLen < 1e-4f) {
        fx = 1.0f; fy = 0.0f;
    } else {
        fx /= fLen; fy /= fLen;
    }
    // 右手系正交右向量 (fx, fy) 顺时针 90° -> (fy, -fx)
    float rx = fy, ry = -fx;

    // 绘制本地视野扇区与中心绿点
    dl->AddTriangleFilled(
        center,
        {center.x - radius * 0.45f, center.y - radius * 0.78f},
        {center.x + radius * 0.45f, center.y - radius * 0.78f},
        IM_COL32(95, 190, 255, 28)
    );
    dl->AddCircleFilled(center, 3.5f, IM_COL32(90, 255, 130, 255));

    float scale = radius / (std::max)(cfg.rangeMeters, 10.0f);
    for (const auto& ent : snap->entities) {
        if (!ent.isAlive() || ent.isLocal) continue;
        float dxM = (ent.position.x - snap->local.position.x) * 0.025f;
        float dyM = (ent.position.y - snap->local.position.y) * 0.025f;

        float localRight = dxM * rx + dyM * ry;
        float localFwd   = dxM * fx + dyM * fy;

        float px = localRight * scale;
        float py = -localFwd * scale; // 雷达向上为前方
        float distPx = std::hypot(px, py);
        if (distPx > radius - 4.0f) {
            float k = (radius - 4.0f) / distPx;
            px *= k;
            py *= k;
        }

        bool isTeam = (ent.team == snap->local.team);
        ImU32 dotCol = isTeam ? IM_COL32(80, 235, 120, 240)
                     : (ent.isDummy ? IM_COL32(70, 215, 255, 245)
                                    : IM_COL32(255, 75, 75, 245));
        dl->AddCircleFilled({center.x + px, center.y + py}, 3.6f, dotCol);
    }

    ImGui::Dummy({side, side});
    ImGui::End();
}

} // namespace star::features
