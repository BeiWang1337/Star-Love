#include "ui/theme.hpp"
#include "ui/ui_widgets.hpp"
#include "imgui.h"
#include <Windows.h>

namespace star::ui {

void applyDarkTheme() {
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding    = 12.0f;
    s.ChildRounding     = 9.0f;
    s.FrameRounding     = 6.0f;
    s.PopupRounding     = 8.0f;
    s.GrabRounding      = 6.0f;
    s.ScrollbarRounding = 6.0f;
    s.ScrollbarSize     = 10.0f;
    s.WindowPadding     = ImVec2(0.0f, 0.0f);
    s.FramePadding      = ImVec2(10.0f, 6.0f);
    s.ItemSpacing       = ImVec2(10.0f, 8.0f);
    s.WindowBorderSize  = 1.0f;
    s.ChildBorderSize   = 1.0f;
    s.PopupBorderSize   = 1.0f;

    ImVec4* c = s.Colors;
    c[ImGuiCol_Text]                 = Palette::TextPrimary;
    c[ImGuiCol_TextDisabled]         = Palette::TextMuted;
    c[ImGuiCol_WindowBg]             = Palette::WindowBg;
    c[ImGuiCol_ChildBg]              = Palette::CardBg;
    c[ImGuiCol_PopupBg]              = {0.082f, 0.098f, 0.141f, 0.98f};
    c[ImGuiCol_Border]               = Palette::Border;
    c[ImGuiCol_FrameBg]              = Palette::WidgetBg;
    c[ImGuiCol_FrameBgHovered]       = Palette::WidgetHover;
    c[ImGuiCol_FrameBgActive]        = {0.20f, 0.24f, 0.34f, 1.00f};
    c[ImGuiCol_TitleBg]              = Palette::SidebarBg;
    c[ImGuiCol_TitleBgActive]        = Palette::SidebarBg;
    c[ImGuiCol_CheckMark]            = Palette::AccentB;
    c[ImGuiCol_SliderGrab]           = Palette::AccentA;
    c[ImGuiCol_SliderGrabActive]     = Palette::AccentB;
    c[ImGuiCol_Button]               = Palette::WidgetBg;
    c[ImGuiCol_ButtonHovered]        = Palette::WidgetHover;
    c[ImGuiCol_ButtonActive]         = {0.24f, 0.30f, 0.44f, 1.00f};
    c[ImGuiCol_Header]               = {0.43f, 0.55f, 1.00f, 0.22f};
    c[ImGuiCol_HeaderHovered]        = {0.43f, 0.55f, 1.00f, 0.35f};
    c[ImGuiCol_HeaderActive]         = {0.29f, 0.78f, 1.00f, 0.45f};
    c[ImGuiCol_Separator]            = Palette::Divider;
    c[ImGuiCol_TableHeaderBg]        = Palette::CardHeader;
    c[ImGuiCol_TableRowBg]           = {0.0f, 0.0f, 0.0f, 0.0f};
    c[ImGuiCol_TableRowBgAlt]        = {1.0f, 1.0f, 1.0f, 0.025f};
    c[ImGuiCol_TableBorderLight]     = Palette::Divider;
    c[ImGuiCol_TableBorderStrong]    = Palette::Border;
    c[ImGuiCol_ScrollbarBg]          = {0.06f, 0.07f, 0.10f, 0.40f};
    c[ImGuiCol_ScrollbarGrab]        = {0.24f, 0.28f, 0.38f, 0.85f};
    c[ImGuiCol_ScrollbarGrabHovered] = {0.35f, 0.43f, 0.62f, 0.95f};
    c[ImGuiCol_ScrollbarGrabActive]  = Palette::AccentA;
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
