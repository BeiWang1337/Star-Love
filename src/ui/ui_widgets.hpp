#pragma once

#include "config/app_config.hpp"
#ifndef IMGUI_DEFINE_MATH_OPERATORS
#define IMGUI_DEFINE_MATH_OPERATORS
#endif
#include "imgui.h"
#include <array>
#include <string>
#include <vector>

namespace star::ui {

/// 全局统一设计色板（深邃黑曜石底座 + 曜蓝/青蓝双色渐变强调）
struct Palette {
    static inline constexpr ImVec4 WindowBg     = {0.055f, 0.063f, 0.090f, 0.96f};
    static inline constexpr ImVec4 SidebarBg    = {0.071f, 0.082f, 0.118f, 0.98f};
    static inline constexpr ImVec4 CardBg       = {0.088f, 0.102f, 0.145f, 0.95f};
    static inline constexpr ImVec4 CardHeader   = {0.110f, 0.129f, 0.184f, 1.00f};
    static inline constexpr ImVec4 WidgetBg     = {0.125f, 0.149f, 0.212f, 1.00f};
    static inline constexpr ImVec4 WidgetHover  = {0.165f, 0.196f, 0.278f, 1.00f};
    static inline constexpr ImVec4 Border       = {0.165f, 0.200f, 0.282f, 0.90f};
    static inline constexpr ImVec4 Divider      = {0.145f, 0.175f, 0.245f, 0.75f};

    static inline constexpr ImVec4 AccentA      = {0.431f, 0.549f, 1.000f, 1.00f}; // #6E8CFF
    static inline constexpr ImVec4 AccentB      = {0.286f, 0.776f, 1.000f, 1.00f}; // #49C6FF
    static inline constexpr ImVec4 TextPrimary  = {0.941f, 0.953f, 0.980f, 1.00f};
    static inline constexpr ImVec4 TextMuted    = {0.502f, 0.549f, 0.659f, 1.00f};

    static inline constexpr ImVec4 MintOk       = {0.220f, 0.851f, 0.588f, 1.00f};
    static inline constexpr ImVec4 AmberWarn    = {0.961f, 0.663f, 0.231f, 1.00f};
    static inline constexpr ImVec4 CoralDanger  = {0.941f, 0.365f, 0.431f, 1.00f};
};

enum class ToastLevel { Info, Success, Warning, Error };

/// 轻量滑动提示管理器（参考 ImGuiMenu 通知机制，右上角渐变入场+倒计时条）
class ToastManager {
public:
    void push(const std::string& message, ToastLevel level = ToastLevel::Info, float durationSec = 2.8f);
    void render(float screenW, float screenH);

private:
    struct Item {
        uint64_t id = 0;
        std::string message;
        ToastLevel level = ToastLevel::Info;
        float elapsed = 0.0f;
        float duration = 2.8f;
        float animAlpha = 0.0f;
        float animY = 0.0f;
    };
    uint64_t nextId_ = 1;
    std::vector<Item> items_;
};

/// 定制矢量导航按钮（矢量图标 + 悬停高光 + 平滑状态色 + 滑入文字）
bool navTab(const char* strId, int iconKind, const char* label, bool selected, float* outCenterY = nullptr);

/// 现代卡片容器（带顶部细微高光条与标题徽章，必须与 endCard() 成对调用）
bool beginCard(const char* title, const char* badge = nullptr, const ImVec2& size = {0.0f, 0.0f});
void endCard();

/// 带副标题与平滑滑块圆点的 Toggle 开关
bool toggleSwitch(const char* label, const char* desc, bool* value);

/// 带渐变进度条、浮动数值胶囊与顺滑推杆的浮点滑动条
bool accentSliderFloat(const char* label, const char* desc, float* v, float vmin, float vmax, const char* fmt = "%.1f");

/// 整数版平滑渐变滑动条
bool accentSliderInt(const char* label, const char* desc, int* v, int vmin, int vmax, const char* fmt = "%d");

/// 渐变圆角交互按钮（accent=true 时带主题色光晕）
bool actionButton(const char* label, const ImVec2& size = {0.0f, 34.0f}, bool accent = false, bool danger = false);

/// 紧凑色块选择器（点击弹出完整 HSV 拾色浮窗）
bool colorSwatchField(const char* label, const char* desc, std::array<float, 4>& rgba);

/// 顶部状态胶囊徽章（带呼吸指示圆点）
void statusPill(const char* label, const char* statusText, const ImVec4& dotColor);

/// 实时交互式 ESP 预览卡片（同步展示方框、17段骨骼、头圈、血盾条与标签效果）
void espPreviewCard(const config::EspConfig& cfg, float width = 0.0f, float height = 316.0f);

} // namespace star::ui
