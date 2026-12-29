#include "ui/theme.hpp"
#include "imgui.h"
#include <Windows.h>

namespace star::ui {

void applyDarkTheme() {
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding    = 8.0f;
    s.ChildRounding     = 6.0f;
    s.FrameRounding     = 5.0f;
    s.PopupRounding     = 6.0f;
    s.GrabRounding      = 4.0f;
    s.ScrollbarRounding = 4.0f;
    s.WindowPadding     = ImVec2(14.0f, 12.0f);
    s.FramePadding      = ImVec2(8.0f, 5.0f);
    s.ItemSpacing       = ImVec2(10.0f, 7.0f);
    s.WindowBorderSize  = 1.0f;
    s.ChildBorderSize   = 1.0f;

    ImVec4* c = s.Colors;
    c[ImGuiCol_Text]                 = ImVec4(0.92f, 0.94f, 0.98f, 1.00f);
    c[ImGuiCol_TextDisabled]         = ImVec4(0.50f, 0.56f, 0.65f, 1.00f);
    c[ImGuiCol_WindowBg]             = ImVec4(0.06f, 0.08f, 0.11f, 0.95f);
    c[ImGuiCol_ChildBg]              = ImVec4(0.09f, 0.11f, 0.15f, 0.92f);
    c[ImGuiCol_PopupBg]              = ImVec4(0.08f, 0.10f, 0.14f, 0.98f);
    c[ImGuiCol_Border]               = ImVec4(0.19f, 0.24f, 0.33f, 0.85f);
    c[ImGuiCol_FrameBg]              = ImVec4(0.12f, 0.15f, 0.21f, 1.00f);
    c[ImGuiCol_FrameBgHovered]       = ImVec4(0.17f, 0.22f, 0.30f, 1.00f);
    c[ImGuiCol_FrameBgActive]        = ImVec4(0.22f, 0.29f, 0.40f, 1.00f);
    c[ImGuiCol_TitleBg]              = ImVec4(0.05f, 0.07f, 0.10f, 1.00f);
    c[ImGuiCol_TitleBgActive]        = ImVec4(0.07f, 0.10f, 0.14f, 1.00f);
    c[ImGuiCol_CheckMark]            = ImVec4(0.35f, 0.68f, 1.00f, 1.00f);
    c[ImGuiCol_SliderGrab]           = ImVec4(0.30f, 0.62f, 0.98f, 1.00f);
    c[ImGuiCol_SliderGrabActive]     = ImVec4(0.45f, 0.74f, 1.00f, 1.00f);
    c[ImGuiCol_Button]               = ImVec4(0.16f, 0.24f, 0.36f, 0.95f);
    c[ImGuiCol_ButtonHovered]        = ImVec4(0.23f, 0.35f, 0.52f, 1.00f);
    c[ImGuiCol_ButtonActive]         = ImVec4(0.28f, 0.46f, 0.70f, 1.00f);
    c[ImGuiCol_Header]               = ImVec4(0.18f, 0.30f, 0.46f, 0.85f);
    c[ImGuiCol_HeaderHovered]        = ImVec4(0.24f, 0.39f, 0.60f, 0.95f);
    c[ImGuiCol_HeaderActive]         = ImVec4(0.30f, 0.48f, 0.72f, 1.00f);
    c[ImGuiCol_Separator]            = ImVec4(0.20f, 0.25f, 0.34f, 0.75f);
    c[ImGuiCol_Tab]                  = ImVec4(0.11f, 0.14f, 0.20f, 1.00f);
    c[ImGuiCol_TabHovered]           = ImVec4(0.24f, 0.42f, 0.64f, 1.00f);
    c[ImGuiCol_TabActive]            = ImVec4(0.22f, 0.38f, 0.58f, 1.00f);
}

void loadChineseFonts(float fontSizePx) {
    ImGuiIO& io = ImGui::GetIO();
    const char* candidates[] = {
        "C:\\Windows\\Fonts\\msyh.ttc",
        "C:\\Windows\\Fonts\\msyh.ttf",
        "C:\\Windows\\Fonts\\simhei.ttf"
    };
    for (const char* path : candidates) {
        if (GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES) {
            ImFont* font = io.Fonts->AddFontFromFileTTF(
                path, fontSizePx, nullptr, io.Fonts->GetGlyphRangesChineseFull());
            if (font) {
                io.FontDefault = font;
                return;
            }
        }
    }
    io.Fonts->AddFontDefault();
}

} // namespace star::ui
