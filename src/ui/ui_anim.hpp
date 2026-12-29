#pragma once

#ifndef IMGUI_DEFINE_MATH_OPERATORS
#define IMGUI_DEFINE_MATH_OPERATORS
#endif
#include "imgui.h"
#include "imgui_internal.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace star::ui::anim {

/// 帧率无关的指数平滑插值步长（适配 60Hz / 144Hz / 240Hz）
inline float deltaStep(float speed) {
    float dt = ImGui::GetIO().DeltaTime;
    if (dt <= 0.0f || dt > 0.1f) dt = 1.0f / 60.0f;
    return 1.0f - std::exp(-speed * dt);
}

inline float easeOutCubic(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    float inv = 1.0f - t;
    return 1.0f - inv * inv * inv;
}

inline float easeInOutQuad(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return (t < 0.5f) ? (2.0f * t * t) : (1.0f - std::pow(-2.0f * t + 2.0f, 2.0f) * 0.5f);
}

/// 按控件 ID 缓存并平滑逼近标量动画状态
inline float smoothFloat(ImGuiID id, float target, float speed = 14.0f, float initialVal = 0.0f) {
    static std::unordered_map<ImGuiID, float> states;
    auto [it, inserted] = states.emplace(id, initialVal);
    if (!inserted) {
        it->second = ImLerp(it->second, target, deltaStep(speed));
        if (std::fabs(target - it->second) < 0.001f) it->second = target;
    }
    return it->second;
}

/// 按控件 ID 缓存并平滑逼近四维颜色动画状态
inline ImVec4 smoothColor(ImGuiID id, const ImVec4& target, float speed = 14.0f) {
    static std::unordered_map<ImGuiID, ImVec4> states;
    auto [it, inserted] = states.emplace(id, target);
    if (!inserted) {
        float t = deltaStep(speed);
        it->second.x = ImLerp(it->second.x, target.x, t);
        it->second.y = ImLerp(it->second.y, target.y, t);
        it->second.z = ImLerp(it->second.z, target.z, t);
        it->second.w = ImLerp(it->second.w, target.w, t);
    }
    return it->second;
}

inline ImU32 colorAlpha(const ImVec4& col, float alphaScale = 1.0f) {
    ImVec4 v = col;
    v.w = std::clamp(v.w * alphaScale * ImGui::GetStyle().Alpha, 0.0f, 1.0f);
    return ImGui::GetColorU32(v);
}

} // namespace star::ui::anim
