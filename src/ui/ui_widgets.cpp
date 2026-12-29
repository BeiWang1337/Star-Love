#include "ui/ui_widgets.hpp"
#include "ui/ui_anim.hpp"
#include "imgui_internal.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace star::ui {

namespace {

void drawNavIcon(ImDrawList* dl, ImVec2 center, int kind, ImU32 col) {
    const float r = 6.2f;
    switch (kind) {
        case 0: { // ESP：眼睛/视框几何符号
            dl->AddRect({center.x - r, center.y - r + 1.0f}, {center.x + r, center.y + r - 1.0f}, col, 2.5f, 0, 1.5f);
            dl->AddCircleFilled(center, 2.1f, col, 16);
            break;
        }
        case 1: { // Aimbot：十字准星圆
            dl->AddCircle(center, r - 0.8f, col, 20, 1.4f);
            dl->AddLine({center.x - r - 1.5f, center.y}, {center.x - 2.0f, center.y}, col, 1.4f);
            dl->AddLine({center.x + 2.0f, center.y}, {center.x + r + 1.5f, center.y}, col, 1.4f);
            dl->AddLine({center.x, center.y - r - 1.5f}, {center.x, center.y - 2.0f}, col, 1.4f);
            dl->AddLine({center.x, center.y + 2.0f}, {center.x, center.y + r + 1.5f}, col, 1.4f);
            break;
        }
        case 2: { // Trigger & Radar：同心脉冲环
            dl->AddCircle(center, r, col, 24, 1.3f);
            dl->AddCircle(center, r * 0.52f, col, 18, 1.2f);
            dl->AddLine(center, {center.x + r * 0.72f, center.y - r * 0.72f}, col, 1.4f);
            break;
        }
        case 3: { // CR3：双层页表芯片/护盾符号
            dl->AddRect({center.x - r + 0.5f, center.y - r + 0.5f}, {center.x + r - 0.5f, center.y + r - 0.5f}, col, 2.0f, 0, 1.4f);
            dl->AddRectFilled({center.x - 2.4f, center.y - 2.4f}, {center.x + 2.4f, center.y + 2.4f}, col, 1.0f);
            break;
        }
        case 4: { // Dumper：终端导出箭头框
            dl->AddRect({center.x - r, center.y - r + 1.0f}, {center.x + r, center.y + r}, col, 2.0f, 0, 1.3f);
            dl->AddLine({center.x, center.y - 3.5f}, {center.x, center.y + 3.0f}, col, 1.5f);
            dl->AddLine({center.x - 3.0f, center.y + 0.3f}, {center.x, center.y + 3.3f}, col, 1.5f);
            dl->AddLine({center.x + 3.0f, center.y + 0.3f}, {center.x, center.y + 3.3f}, col, 1.5f);
            break;
        }
        default: { // System：控制滑块三条横线
            for (int row = -1; row <= 1; ++row) {
                float y = center.y + static_cast<float>(row) * 4.0f;
                dl->AddLine({center.x - r, y}, {center.x + r, y}, col, 1.4f);
                float kx = center.x + (row == 0 ? 2.6f : -2.2f);
                dl->AddCircleFilled({kx, y}, 1.9f, col, 12);
            }
            break;
        }
    }
}

void drawAccentGradientRect(ImDrawList* dl, ImVec2 pMin, ImVec2 pMax, float alphaScale) {
    ImU32 cL = anim::colorAlpha(Palette::AccentA, alphaScale);
    ImU32 cR = anim::colorAlpha(Palette::AccentB, alphaScale);
    dl->AddRectFilledMultiColor(pMin, pMax, cL, cR, cR, cL);
}

} // namespace

// -----------------------------------------------------------------------------
// ToastManager
// -----------------------------------------------------------------------------
void ToastManager::push(const std::string& message, ToastLevel level, float durationSec) {
    Item it;
    it.id = nextId_++;
    it.message = message;
    it.level = level;
    it.duration = (std::max)(1.0f, durationSec);
    items_.push_back(std::move(it));
    if (items_.size() > 5) {
        items_.erase(items_.begin());
    }
}

void ToastManager::render(float screenW, float /*screenH*/) {
    if (items_.empty()) return;
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    if (!dl) return;

    float dt = ImGui::GetIO().DeltaTime;
    if (dt <= 0.0f || dt > 0.1f) dt = 1.0f / 60.0f;

    float targetY = 20.0f;
    for (size_t i = 0; i < items_.size();) {
        auto& item = items_[i];
        item.elapsed += dt;
        bool active = (item.elapsed < item.duration);
        float targetAlpha = active ? 1.0f : 0.0f;
        item.animAlpha = ImLerp(item.animAlpha, targetAlpha, anim::deltaStep(active ? 14.0f : 10.0f));
        if (item.animY < 1.0f) item.animY = targetY;
        item.animY = ImLerp(item.animY, targetY, anim::deltaStep(16.0f));

        if (!active && item.animAlpha < 0.02f) {
            items_.erase(items_.begin() + static_cast<ptrdiff_t>(i));
            continue;
        }

        ImVec2 txtSz = ImGui::CalcTextSize(item.message.c_str(), nullptr, false, 300.0f);
        float boxW = std::clamp(txtSz.x + 42.0f, 220.0f, 360.0f);
        float boxH = (std::max)(38.0f, txtSz.y + 18.0f);
        float slideX = (1.0f - item.animAlpha) * 28.0f;
        ImVec2 pMin{screenW - boxW - 22.0f + slideX, item.animY};
        ImVec2 pMax{pMin.x + boxW, pMin.y + boxH};

        ImVec4 stripeCol = Palette::AccentA;
        if (item.level == ToastLevel::Success) stripeCol = Palette::MintOk;
        else if (item.level == ToastLevel::Warning) stripeCol = Palette::AmberWarn;
        else if (item.level == ToastLevel::Error) stripeCol = Palette::CoralDanger;

        ImVec4 bgCol = Palette::CardBg;
        bgCol.w = 0.96f * item.animAlpha;
        ImVec4 brdCol = Palette::Border;
        brdCol.w = 0.90f * item.animAlpha;
        ImVec4 stCol = stripeCol;
        stCol.w = item.animAlpha;
        ImVec4 txtCol = Palette::TextPrimary;
        txtCol.w = item.animAlpha;

        dl->AddRectFilled(pMin, pMax, ImGui::GetColorU32(bgCol), 8.0f);
        dl->AddRect(pMin, pMax, ImGui::GetColorU32(brdCol), 8.0f, 0, 1.0f);
        // 左侧状态色条与底部倒计时条
        dl->AddRectFilled({pMin.x + 4.0f, pMin.y + 7.0f}, {pMin.x + 7.5f, pMax.y - 7.0f},
                          ImGui::GetColorU32(stCol), 2.0f);

        float remain = std::clamp(1.0f - (item.elapsed / item.duration), 0.0f, 1.0f);
        dl->AddRectFilled({pMin.x + 8.0f, pMax.y - 3.0f},
                          {pMin.x + 8.0f + (boxW - 16.0f) * remain, pMax.y - 1.5f},
                          ImGui::GetColorU32(stCol), 1.0f);

        dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(),
                    {pMin.x + 16.0f, pMin.y + (boxH - txtSz.y) * 0.5f - 1.0f},
                    ImGui::GetColorU32(txtCol), item.message.c_str(), nullptr, 300.0f);

        targetY += boxH + 8.0f;
        ++i;
    }
}

// -----------------------------------------------------------------------------
// Custom Interactive Widgets
// -----------------------------------------------------------------------------
bool navTab(const char* strId, int iconKind, const char* label, bool selected, float* outCenterY) {
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    if (window->SkipItems) return false;

    ImGuiID id = window->GetID(strId);
    ImVec2 pos = window->DC.CursorPos;
    float availW = ImGui::GetContentRegionAvail().x;
    ImVec2 size{availW, 38.0f};
    ImRect bb{pos, pos + size};

    ImGui::ItemSize(bb, 0.0f);
    if (!ImGui::ItemAdd(bb, id)) return false;

    bool hovered = false, held = false;
    bool pressed = ImGui::ButtonBehavior(bb, id, &hovered, &held);

    if (outCenterY && selected) {
        *outCenterY = bb.GetCenter().y;
    }

    float selAnim = anim::smoothFloat(id + 1, selected ? 1.0f : 0.0f, 15.0f, selected ? 1.0f : 0.0f);
    float hovAnim = anim::smoothFloat(id + 2, hovered ? 1.0f : 0.0f, 18.0f, 0.0f);
    float slideX  = selAnim * 4.0f;

    ImDrawList* dl = window->DrawList;
    ImVec4 bgTarget = selected
        ? Palette::WidgetHover
        : (hovered ? ImVec4(0.11f, 0.13f, 0.19f, 0.85f) : ImVec4(0.08f, 0.09f, 0.14f, 0.0f));
    ImVec4 bgCol = anim::smoothColor(id + 3, bgTarget, 16.0f);
    if (bgCol.w > 0.01f) {
        dl->AddRectFilled(bb.Min, bb.Max, anim::colorAlpha(bgCol), 7.0f);
    }
    if (selAnim > 0.02f) {
        ImVec4 glow = Palette::AccentA;
        glow.w = 0.22f * selAnim;
        dl->AddRect(bb.Min, bb.Max, anim::colorAlpha(glow), 7.0f, 0, 1.0f);
    }

    ImVec4 iconTextCol = ImLerp(
        hovered ? Palette::TextPrimary : Palette::TextMuted,
        Palette::TextPrimary,
        selAnim);
    ImVec4 iconAccent = ImLerp(iconTextCol, Palette::AccentB, selAnim * 0.85f + hovAnim * 0.25f);

    drawNavIcon(dl, {bb.Min.x + 20.0f + slideX * 0.4f, bb.GetCenter().y},
                iconKind, anim::colorAlpha(iconAccent));

    ImVec2 txtSz = ImGui::CalcTextSize(label);
    dl->AddText({bb.Min.x + 38.0f + slideX, bb.GetCenter().y - txtSz.y * 0.5f},
                anim::colorAlpha(iconTextCol), label);

    return pressed;
}

bool beginCard(const char* title, const char* badge, const ImVec2& size) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, Palette::CardBg);
    ImGui::PushStyleColor(ImGuiCol_Border, Palette::Border);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 9.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f, 12.0f));

    bool ok = ImGui::BeginChild(title, size, ImGuiChildFlags_Border | ImGuiChildFlags_AutoResizeY);
    if (ok) {
        ImGuiWindow* win = ImGui::GetCurrentWindow();
        ImDrawList* dl = win->DrawList;
        ImVec2 rMin = win->Pos;
        ImVec2 rMax{win->Pos.x + win->Size.x, win->Pos.y + 34.0f};

        dl->AddRectFilled(rMin, rMax, anim::colorAlpha(Palette::CardHeader, 0.85f), 9.0f, ImDrawFlags_RoundCornersTop);
        dl->AddLine({rMin.x, rMax.y}, {rMax.x, rMax.y}, anim::colorAlpha(Palette::Divider), 1.0f);

        // 顶部柔和主题辉光细线
        drawAccentGradientRect(dl, {rMin.x + 14.0f, rMin.y}, {rMax.x - 14.0f, rMin.y + 2.0f}, 0.85f);

        ImVec2 titleSz = ImGui::CalcTextSize(title);
        dl->AddText({rMin.x + 14.0f, rMin.y + (34.0f - titleSz.y) * 0.5f},
                    anim::colorAlpha(Palette::TextPrimary), title);

        if (badge && badge[0] != '\0') {
            ImVec2 bSz = ImGui::CalcTextSize(badge);
            ImVec2 bMin{rMax.x - bSz.x - 24.0f, rMin.y + 8.0f};
            ImVec2 bMax{rMax.x - 12.0f, rMin.y + 26.0f};
            dl->AddRectFilled(bMin, bMax, anim::colorAlpha(Palette::AccentA, 0.16f), 5.0f);
            dl->AddRect(bMin, bMax, anim::colorAlpha(Palette::AccentA, 0.45f), 5.0f);
            dl->AddText({bMin.x + 6.0f, bMin.y + (18.0f - bSz.y) * 0.5f},
                        anim::colorAlpha(Palette::AccentB), badge);
        }

        ImGui::SetCursorPosY(38.0f);
        ImGui::BeginGroup();
    }
    return ok;
}

void endCard() {
    ImGui::EndGroup();
    ImGui::Spacing();
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);
}

bool toggleSwitch(const char* label, const char* desc, bool* value) {
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    if (window->SkipItems || !value) return false;

    ImGuiID id = window->GetID(label);
    ImVec2 pos = window->DC.CursorPos;
    float availW = ImGui::GetContentRegionAvail().x;
    bool hasDesc = (desc && desc[0] != '\0');
    float rowH = hasDesc ? 42.0f : 30.0f;

    ImRect bb{pos, {pos.x + availW, pos.y + rowH}};
    ImGui::ItemSize(bb, 2.0f);
    if (!ImGui::ItemAdd(bb, id)) return false;

    bool hovered = false, held = false;
    bool pressed = ImGui::ButtonBehavior(bb, id, &hovered, &held);
    if (pressed) *value = !(*value);

    float onAnim  = anim::smoothFloat(id + 1, *value ? 1.0f : 0.0f, 18.0f, *value ? 1.0f : 0.0f);
    float hovAnim = anim::smoothFloat(id + 2, hovered ? 1.0f : 0.0f, 16.0f, 0.0f);

    ImDrawList* dl = window->DrawList;
    if (hovAnim > 0.02f) {
        dl->AddRectFilled({bb.Min.x - 4.0f, bb.Min.y}, {bb.Max.x + 4.0f, bb.Max.y},
                          anim::colorAlpha(Palette::WidgetBg, 0.42f * hovAnim), 6.0f);
    }

    ImVec4 titleCol = ImLerp(Palette::TextMuted, Palette::TextPrimary, 0.45f + 0.55f * (std::max)(onAnim, hovAnim));
    ImVec2 lblSz = ImGui::CalcTextSize(label);
    float textY = hasDesc ? (bb.Min.y + 4.0f) : (bb.GetCenter().y - lblSz.y * 0.5f);
    dl->AddText({bb.Min.x + 2.0f, textY}, anim::colorAlpha(titleCol), label);

    if (hasDesc) {
        dl->AddText(ImGui::GetFont(), ImGui::GetFontSize() * 0.86f,
                    {bb.Min.x + 2.0f, bb.Min.y + 22.0f},
                    anim::colorAlpha(Palette::TextMuted, 0.85f), desc);
    }

    // 右侧滑动胶囊开关（参考 takegui #22）
    const float trackW = 36.0f;
    const float trackH = 18.0f;
    ImVec2 trMin{bb.Max.x - trackW - 2.0f, bb.GetCenter().y - trackH * 0.5f};
    ImVec2 trMax{trMin.x + trackW, trMin.y + trackH};

    ImVec4 trCol = ImLerp(Palette::WidgetBg, Palette::AccentA, onAnim);
    if (hovered && !*value) trCol = ImLerp(trCol, Palette::WidgetHover, 0.6f);
    dl->AddRectFilled(trMin, trMax, anim::colorAlpha(trCol), trackH * 0.5f);
    dl->AddRect(trMin, trMax, anim::colorAlpha(ImLerp(Palette::Border, Palette::AccentB, onAnim)), trackH * 0.5f);

    float knobX = ImLerp(trMin.x + 9.0f, trMax.x - 9.0f, onAnim);
    float knobR = 6.2f + hovAnim * 0.5f;
    if (onAnim > 0.05f) {
        dl->AddCircleFilled({knobX, trMin.y + trackH * 0.5f}, knobR + 2.5f,
                            anim::colorAlpha(Palette::AccentB, 0.20f * onAnim), 16);
    }
    ImVec4 knobCol = ImLerp(ImVec4(0.62f, 0.67f, 0.78f, 1.0f), ImVec4(1.0f, 1.0f, 1.0f, 1.0f), onAnim);
    dl->AddCircleFilled({knobX, trMin.y + trackH * 0.5f}, knobR, anim::colorAlpha(knobCol), 16);

    return pressed;
}

bool accentSliderFloat(const char* label, const char* desc, float* v, float vmin, float vmax, const char* fmt) {
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    if (window->SkipItems || !v || vmax <= vmin) return false;

    ImGuiID id = window->GetID(label);
    ImVec2 pos = window->DC.CursorPos;
    float availW = ImGui::GetContentRegionAvail().x;
    bool hasDesc = (desc && desc[0] != '\0');
    float rowH = hasDesc ? 54.0f : 42.0f;

    ImRect bb{pos, {pos.x + availW, pos.y + rowH}};
    ImGui::ItemSize(bb, 3.0f);
    if (!ImGui::ItemAdd(bb, id)) return false;

    ImVec2 trackMin{bb.Min.x + 2.0f, bb.Max.y - 13.0f};
    ImVec2 trackMax{bb.Max.x - 2.0f, bb.Max.y - 6.0f};
    ImRect hitRect{{trackMin.x - 4.0f, trackMin.y - 6.0f}, {trackMax.x + 4.0f, trackMax.y + 6.0f}};

    bool hovered = false, held = false;
    ImGui::ButtonBehavior(hitRect, id, &hovered, &held);

    bool changed = false;
    if (held) {
        float normMouse = ImSaturate((ImGui::GetIO().MousePos.x - trackMin.x) / (trackMax.x - trackMin.x));
        float nextVal = vmin + normMouse * (vmax - vmin);
        if (std::fabs(nextVal - *v) > 1e-5f) {
            *v = nextVal;
            changed = true;
        }
    }

    float normVal  = ImSaturate((*v - vmin) / (vmax - vmin));
    float visNorm  = anim::smoothFloat(id + 1, normVal, 24.0f, normVal);
    float actAnim  = anim::smoothFloat(id + 2, (hovered || held) ? 1.0f : 0.0f, 16.0f, 0.0f);

    ImDrawList* dl = window->DrawList;
    dl->AddText({bb.Min.x + 2.0f, bb.Min.y + 2.0f},
                anim::colorAlpha(ImLerp(Palette::TextPrimary, ImVec4(1, 1, 1, 1), actAnim)), label);

    char valBuf[64];
    std::snprintf(valBuf, sizeof(valBuf), fmt, *v);
    ImVec2 valSz = ImGui::CalcTextSize(valBuf);
    ImVec2 pillMin{bb.Max.x - valSz.x - 14.0f, bb.Min.y + 1.0f};
    ImVec2 pillMax{bb.Max.x - 2.0f, bb.Min.y + valSz.y + 5.0f};
    dl->AddRectFilled(pillMin, pillMax, anim::colorAlpha(Palette::WidgetBg), 4.0f);
    dl->AddText({pillMin.x + 6.0f, pillMin.y + 2.0f},
                anim::colorAlpha(ImLerp(Palette::AccentB, ImVec4(1, 1, 1, 1), held ? 0.5f : 0.0f)), valBuf);

    if (hasDesc) {
        dl->AddText(ImGui::GetFont(), ImGui::GetFontSize() * 0.85f,
                    {bb.Min.x + 2.0f, bb.Min.y + 20.0f},
                    anim::colorAlpha(Palette::TextMuted, 0.85f), desc);
    }

    // 轨道与渐变进度条
    dl->AddRectFilled(trackMin, trackMax, anim::colorAlpha(Palette::WidgetBg), 3.5f);
    float fillW = (trackMax.x - trackMin.x) * visNorm;
    if (fillW > 2.0f) {
        dl->PushClipRect(trackMin, {trackMin.x + fillW, trackMax.y}, true);
        drawAccentGradientRect(dl, trackMin, {trackMin.x + fillW, trackMax.y}, 1.0f);
        dl->PopClipRect();
    }

    float knobX = std::clamp(trackMin.x + fillW, trackMin.x + 5.0f, trackMax.x - 5.0f);
    float knobY = (trackMin.y + trackMax.y) * 0.5f;
    float knobR = 5.4f + actAnim * 1.3f;
    if (actAnim > 0.05f) {
        dl->AddCircleFilled({knobX, knobY}, knobR + 3.0f, anim::colorAlpha(Palette::AccentB, 0.25f * actAnim), 16);
    }
    dl->AddCircleFilled({knobX, knobY}, knobR, anim::colorAlpha(Palette::TextPrimary), 16);
    dl->AddCircle({knobX, knobY}, knobR, anim::colorAlpha(Palette::AccentA), 16, 1.5f);

    return changed;
}

bool accentSliderInt(const char* label, const char* desc, int* v, int vmin, int vmax, const char* fmt) {
    if (!v) return false;
    float fv = static_cast<float>(*v);
    bool changed = accentSliderFloat(label, desc, &fv, static_cast<float>(vmin), static_cast<float>(vmax), "%.0f");
    (void)fmt;
    int rounded = static_cast<int>(std::lround(fv));
    rounded = std::clamp(rounded, vmin, vmax);
    if (rounded != *v) {
        *v = rounded;
        return true;
    }
    return changed;
}

bool actionButton(const char* label, const ImVec2& sizeArg, bool accent, bool danger) {
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    if (window->SkipItems) return false;

    ImGuiID id = window->GetID(label);
    ImVec2 txtSz = ImGui::CalcTextSize(label);
    float w = (sizeArg.x > 0.0f) ? sizeArg.x : (sizeArg.x < 0.0f ? ImGui::GetContentRegionAvail().x : (txtSz.x + 28.0f));
    float h = (sizeArg.y > 0.0f) ? sizeArg.y : 34.0f;

    ImVec2 pos = window->DC.CursorPos;
    ImRect bb{pos, {pos.x + w, pos.y + h}};
    ImGui::ItemSize(bb, 2.0f);
    if (!ImGui::ItemAdd(bb, id)) return false;

    bool hovered = false, held = false;
    bool pressed = ImGui::ButtonBehavior(bb, id, &hovered, &held);

    float hov = anim::smoothFloat(id + 1, hovered ? 1.0f : 0.0f, 18.0f, 0.0f);
    float hld = anim::smoothFloat(id + 2, held ? 1.0f : 0.0f, 24.0f, 0.0f);

    ImDrawList* dl = window->DrawList;
    if (accent) {
        ImVec4 cA = ImLerp(Palette::AccentA, Palette::AccentB, hov * 0.45f);
        if (held) cA = ImLerp(cA, ImVec4(1, 1, 1, 1), 0.15f);
        dl->AddRectFilled(bb.Min, bb.Max, anim::colorAlpha(cA, 0.88f + 0.12f * hov), 7.0f);
    } else if (danger) {
        ImVec4 cD = ImLerp(ImVec4(0.32f, 0.13f, 0.16f, 0.92f), Palette::CoralDanger, hov * 0.65f + hld * 0.2f);
        dl->AddRectFilled(bb.Min, bb.Max, anim::colorAlpha(cD), 7.0f);
        dl->AddRect(bb.Min, bb.Max, anim::colorAlpha(Palette::CoralDanger, 0.65f), 7.0f);
    } else {
        ImVec4 cB = ImLerp(Palette::WidgetBg, Palette::WidgetHover, hov);
        dl->AddRectFilled(bb.Min, bb.Max, anim::colorAlpha(cB), 7.0f);
        dl->AddRect(bb.Min, bb.Max, anim::colorAlpha(ImLerp(Palette::Border, Palette::AccentA, hov)), 7.0f);
    }

    dl->AddText({bb.GetCenter().x - txtSz.x * 0.5f, bb.GetCenter().y - txtSz.y * 0.5f},
                anim::colorAlpha(accent ? ImVec4(0.04f, 0.06f, 0.10f, 1.0f) : Palette::TextPrimary),
                label);
    return pressed;
}

bool colorSwatchField(const char* label, const char* desc, std::array<float, 4>& rgba) {
    ImGui::PushID(label);
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    ImVec2 pos = window->DC.CursorPos;
    float availW = ImGui::GetContentRegionAvail().x;
    bool hasDesc = (desc && desc[0] != '\0');
    float rowH = hasDesc ? 38.0f : 28.0f;

    ImRect bb{pos, {pos.x + availW, pos.y + rowH}};
    ImGui::ItemSize(bb, 2.0f);
    ImGuiID id = window->GetID("##swatch");
    bool changed = false;
    if (ImGui::ItemAdd(bb, id)) {
        bool hovered = false, held = false;
        if (ImGui::ButtonBehavior(bb, id, &hovered, &held)) {
            ImGui::OpenPopup("##color_popup");
        }
        float hov = anim::smoothFloat(id + 1, hovered ? 1.0f : 0.0f, 16.0f, 0.0f);
        ImDrawList* dl = window->DrawList;
        if (hov > 0.02f) {
            dl->AddRectFilled(bb.Min, bb.Max, anim::colorAlpha(Palette::WidgetBg, 0.4f * hov), 6.0f);
        }
        ImVec2 lsz = ImGui::CalcTextSize(label);
        dl->AddText({bb.Min.x + 2.0f, hasDesc ? bb.Min.y + 3.0f : bb.GetCenter().y - lsz.y * 0.5f},
                    anim::colorAlpha(Palette::TextPrimary), label);
        if (hasDesc) {
            dl->AddText(ImGui::GetFont(), ImGui::GetFontSize() * 0.85f,
                        {bb.Min.x + 2.0f, bb.Min.y + 20.0f},
                        anim::colorAlpha(Palette::TextMuted, 0.85f), desc);
        }

        ImVec2 swMin{bb.Max.x - 42.0f, bb.GetCenter().y - 9.0f};
        ImVec2 swMax{bb.Max.x - 4.0f, bb.GetCenter().y + 9.0f};
        ImVec4 cVec{rgba[0], rgba[1], rgba[2], rgba[3]};
        dl->AddRectFilled(swMin, swMax, anim::colorAlpha(cVec), 5.0f);
        dl->AddRect(swMin, swMax, anim::colorAlpha(Palette::Border), 5.0f, 0, 1.2f);
    }

    if (ImGui::BeginPopup("##color_popup")) {
        if (ImGui::ColorPicker4("##picker", rgba.data(),
                                ImGuiColorEditFlags_NoSidePreview | ImGuiColorEditFlags_AlphaBar)) {
            changed = true;
        }
        ImGui::EndPopup();
    }
    ImGui::PopID();
    return changed;
}

void statusPill(const char* label, const char* statusText, const ImVec4& dotColor) {
    char buf[128];
    std::snprintf(buf, sizeof(buf), "%s: %s", label, statusText);
    ImVec2 txtSz = ImGui::CalcTextSize(buf);
    ImVec2 size{txtSz.x + 26.0f, 24.0f};

    ImGuiWindow* win = ImGui::GetCurrentWindow();
    ImVec2 pMin = win->DC.CursorPos;
    ImVec2 pMax{pMin.x + size.x, pMin.y + size.y};
    ImGui::ItemSize(size);
    if (!ImGui::ItemAdd({pMin, pMax}, win->GetID(buf))) return;

    ImDrawList* dl = win->DrawList;
    dl->AddRectFilled(pMin, pMax, anim::colorAlpha(Palette::WidgetBg, 0.90f), 12.0f);
    dl->AddRect(pMin, pMax, anim::colorAlpha(Palette::Border), 12.0f);

    float pulse = 0.65f + 0.35f * std::sin(static_cast<float>(ImGui::GetTime()) * 3.5f);
    ImVec2 dotC{pMin.x + 11.0f, pMin.y + size.y * 0.5f};
    dl->AddCircleFilled(dotC, 5.2f, anim::colorAlpha(dotColor, 0.25f * pulse), 14);
    dl->AddCircleFilled(dotC, 3.1f, anim::colorAlpha(dotColor), 14);

    dl->AddText({pMin.x + 19.0f, pMin.y + (size.y - txtSz.y) * 0.5f - 0.5f},
                anim::colorAlpha(Palette::TextPrimary), buf);
}

void espPreviewCard(const config::EspConfig& cfg, float width, float height) {
    if (!beginCard("实时视觉预览", "LIVE PREVIEW", {width, height})) {
        endCard();
        return;
    }

    ImVec2 avail = ImGui::GetContentRegionAvail();
    float w = (std::max)(180.0f, avail.x);
    float h = (std::max)(210.0f, height - 56.0f);
    ImVec2 pMin = ImGui::GetCursorScreenPos();
    ImVec2 pMax{pMin.x + w, pMin.y + h};
    ImGui::Dummy({w, h});

    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(pMin, pMax, anim::colorAlpha({0.05f, 0.06f, 0.09f, 1.0f}), 7.0f);
    dl->AddRect(pMin, pMax, anim::colorAlpha(Palette::Divider), 7.0f);

    // 淡网格背景增加战术监视质感
    for (float gx = pMin.x + 24.0f; gx < pMax.x - 8.0f; gx += 24.0f) {
        dl->AddLine({gx, pMin.y + 4.0f}, {gx, pMax.y - 4.0f}, IM_COL32(255, 255, 255, 10));
    }
    for (float gy = pMin.y + 24.0f; gy < pMax.y - 8.0f; gy += 24.0f) {
        dl->AddLine({pMin.x + 4.0f, gy}, {pMax.x - 4.0f, gy}, IM_COL32(255, 255, 255, 10));
    }

    // 预设归一化火柴人 17 核心骨骼姿态 + 可选呼吸微动
    float breath = std::sin(static_cast<float>(ImGui::GetTime()) * 2.2f) * 1.4f;
    float cx = pMin.x + w * 0.5f;
    float boxH = h * 0.62f;
    float boxW = boxH * 0.48f;
    float boxY = pMin.y + (h - boxH) * 0.5f + 4.0f;
    float boxX = cx - boxW * 0.5f;

    ImU32 boxCol  = anim::colorAlpha({cfg.dummyColor[0], cfg.dummyColor[1], cfg.dummyColor[2], cfg.dummyColor[3]});
    ImU32 skelCol = anim::colorAlpha({cfg.skeletonColor[0], cfg.skeletonColor[1], cfg.skeletonColor[2], cfg.skeletonColor[3]});

    // 关节局部坐标 (归一化到框内)
    auto pt = [&](float nx, float ny) -> ImVec2 {
        return {boxX + nx * boxW, boxY + ny * boxH + breath * (1.0f - ny)};
    };
    ImVec2 head   = pt(0.50f, 0.12f);
    ImVec2 neck   = pt(0.50f, 0.21f);
    ImVec2 chest  = pt(0.50f, 0.30f);
    ImVec2 pelvis = pt(0.50f, 0.53f);
    ImVec2 lSho   = pt(0.28f, 0.28f), lElb = pt(0.20f, 0.43f), lWri = pt(0.26f, 0.55f);
    ImVec2 rSho   = pt(0.72f, 0.28f), rElb = pt(0.80f, 0.43f), rWri = pt(0.73f, 0.55f);
    ImVec2 lHip   = pt(0.37f, 0.55f), lKne = pt(0.33f, 0.75f), lAnk = pt(0.32f, 0.93f);
    ImVec2 rHip   = pt(0.63f, 0.55f), rKne = pt(0.67f, 0.75f), rAnk = pt(0.69f, 0.93f);

    if (cfg.enabled) {
        if (cfg.showSnaplines) {
            dl->AddLine({pMin.x + w * 0.5f, pMax.y - 2.0f}, {cx, boxY + boxH},
                        anim::colorAlpha(Palette::AccentB, 0.45f), 1.0f);
        }
        if (cfg.showSkeleton) {
            const float st = cfg.skeletonThickness;
            dl->AddLine(head, neck, skelCol, st);
            dl->AddLine(neck, chest, skelCol, st);
            dl->AddLine(chest, pelvis, skelCol, st);
            dl->AddLine(chest, lSho, skelCol, st); dl->AddLine(lSho, lElb, skelCol, st); dl->AddLine(lElb, lWri, skelCol, st);
            dl->AddLine(chest, rSho, skelCol, st); dl->AddLine(rSho, rElb, skelCol, st); dl->AddLine(rElb, rWri, skelCol, st);
            dl->AddLine(pelvis, lHip, skelCol, st); dl->AddLine(lHip, lKne, skelCol, st); dl->AddLine(lKne, lAnk, skelCol, st);
            dl->AddLine(pelvis, rHip, skelCol, st); dl->AddLine(rHip, rKne, skelCol, st); dl->AddLine(rKne, rAnk, skelCol, st);
            if (cfg.showHeadCircle) {
                dl->AddCircle(head, 9.5f, skelCol, 20, st);
            }
        }
        if (cfg.showBoxes) {
            const float bt = cfg.boxThickness;
            if (cfg.cornerBox) {
                float lw = boxW * 0.28f, lh = boxH * 0.22f;
                float r = boxX + boxW, b = boxY + boxH;
                dl->AddLine({boxX, boxY}, {boxX + lw, boxY}, boxCol, bt);
                dl->AddLine({boxX, boxY}, {boxX, boxY + lh}, boxCol, bt);
                dl->AddLine({r, boxY}, {r - lw, boxY}, boxCol, bt);
                dl->AddLine({r, boxY}, {r, boxY + lh}, boxCol, bt);
                dl->AddLine({boxX, b}, {boxX + lw, b}, boxCol, bt);
                dl->AddLine({boxX, b}, {boxX, b - lh}, boxCol, bt);
                dl->AddLine({r, b}, {r - lw, b}, boxCol, bt);
                dl->AddLine({r, b}, {r, b - lh}, boxCol, bt);
            } else {
                dl->AddRect({boxX, boxY}, {boxX + boxW, boxY + boxH}, boxCol, 0.0f, 0, bt);
            }
        }
        if (cfg.showHealthBar) {
            dl->AddRectFilled({boxX - 7.0f, boxY}, {boxX - 3.5f, boxY + boxH}, IM_COL32(15, 18, 24, 210));
            dl->AddRectFilled({boxX - 6.5f, boxY + boxH * 0.12f}, {boxX - 4.0f, boxY + boxH}, IM_COL32(68, 235, 130, 240));
        }
        if (cfg.showShieldBar) {
            float sx = boxX + boxW + 3.5f;
            dl->AddRectFilled({sx, boxY}, {sx + 3.5f, boxY + boxH}, IM_COL32(15, 18, 24, 210));
            dl->AddRectFilled({sx + 0.5f, boxY + boxH * 0.25f}, {sx + 3.0f, boxY + boxH}, IM_COL32(175, 110, 255, 240));
        }
        if (cfg.showDistance || cfg.showTeamInfo) {
            const char* tag = cfg.showDistance ? "[BOT] T97  21m" : "[BOT] T97";
            ImVec2 tsz = ImGui::CalcTextSize(tag);
            dl->AddText({cx - tsz.x * 0.5f, boxY - tsz.y - 4.0f}, IM_COL32(238, 244, 255, 240), tag);
        }
        if (cfg.showModelName) {
            const char* mdl = "dummie_medium_training.rmdl";
            ImVec2 msz = ImGui::CalcTextSize(mdl);
            dl->AddText(ImGui::GetFont(), ImGui::GetFontSize() * 0.85f,
                        {cx - msz.x * 0.42f, boxY + boxH + 4.0f},
                        anim::colorAlpha(Palette::TextMuted), mdl);
        }
    } else {
        const char* offTxt = "ESP 已关闭";
        ImVec2 osz = ImGui::CalcTextSize(offTxt);
        dl->AddText({cx - osz.x * 0.5f, pMin.y + h * 0.5f - osz.y * 0.5f},
                    anim::colorAlpha(Palette::TextMuted), offTxt);
    }

    endCard();
}

} // namespace star::ui
