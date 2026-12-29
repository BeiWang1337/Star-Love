#include "ui/menu_ui.hpp"
#include "ui/ui_anim.hpp"
#include "game/offsets.hpp"
#include "imgui.h"
#include "imgui_internal.h"
#include "input/hotkey_manager.hpp"

#include <algorithm>
#include <cstdio>

namespace star::ui {

namespace {
void keySelectorCombo(const char* label, int& vk) {
    struct KeyOpt { int vk; const char* name; };
    static constexpr KeyOpt kOpts[] = {
        {0x02, "鼠标右键 (RBUTTON)"},
        {0x05, "鼠标侧键 X1"},
        {0x06, "鼠标侧键 X2"},
        {0x10, "Left/Right Shift"},
        {0x11, "Ctrl"},
        {0x12, "Alt"},
        {0x2D, "Insert"},
        {0x23, "End"},
        {0x70, "F1"},
        {0x71, "F2"},
        {0x72, "F3"},
        {0x73, "F4"},
        {'E',  "E 键"},
        {'F',  "F 键"},
        {'V',  "V 键"}
    };
    std::string cur = input::HotkeyManager::keyName(vk);
    ImGui::TextColored(Palette::TextMuted, "%s", label);
    ImGui::SetNextItemWidth(-1.0f);
    std::string comboId = std::string("##") + label;
    if (ImGui::BeginCombo(comboId.c_str(), cur.c_str())) {
        for (const auto& opt : kOpts) {
            bool selected = (opt.vk == vk);
            if (ImGui::Selectable(opt.name, selected)) vk = opt.vk;
            if (selected) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
}
} // namespace

MenuUI::~MenuUI() {
    if (dumpWorker_.joinable()) {
        dumpWorker_.join();
    }
}

void MenuUI::render(bool menuOpen, Context& ctx) {
    const ImVec2 disp = ImGui::GetIO().DisplaySize;
    toasts_.render(disp.x > 1.0f ? disp.x : 1920.0f, disp.y > 1.0f ? disp.y : 1080.0f);

    // 菜单开合平滑动效（关菜单时立即放行输入并在 ~110ms 内淡出收起）
    float targetMenu = menuOpen ? 1.0f : 0.0f;
    menuAlpha_ = ImLerp(menuAlpha_, targetMenu, anim::deltaStep(menuOpen ? 16.0f : 22.0f));
    if (!menuOpen && menuAlpha_ < 0.02f) {
        menuAlpha_ = 0.0f;
        return;
    }

    // 标签页交叉淡入淡出
    if (pendingTab_ != activeTab_) {
        pageAlpha_ = ImLerp(pageAlpha_, 0.0f, anim::deltaStep(26.0f));
        if (pageAlpha_ < 0.06f) {
            activeTab_ = pendingTab_;
            pageAlpha_ = 0.06f;
        }
    } else {
        pageAlpha_ = ImLerp(pageAlpha_, 1.0f, anim::deltaStep(16.0f));
    }

    ImGui::SetNextWindowSize(ImVec2(880.0f, 600.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2(140.0f, 90.0f), ImGuiCond_FirstUseEver);

    ImGuiWindowFlags winFlags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
                                ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
    if (!menuOpen) {
        winFlags |= ImGuiWindowFlags_NoInputs;
    }

    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, std::clamp(menuAlpha_, 0.0f, 1.0f));
    if (!ImGui::Begin("##StarLoveShell", nullptr, winFlags)) {
        ImGui::End();
        ImGui::PopStyleVar();
        return;
    }

    ImGuiWindow* rootWin = ImGui::GetCurrentWindow();
    ImDrawList* dl = rootWin->DrawList;
    const ImVec2 wMin = rootWin->Pos;
    const ImVec2 wMax = wMin + rootWin->Size;

    // 顶部品牌导航条（48px）
    const float headerH = 48.0f;
    dl->AddRectFilled(wMin, {wMax.x, wMin.y + headerH}, anim::colorAlpha(Palette::SidebarBg),
                      12.0f, ImDrawFlags_RoundCornersTop);
    dl->AddLine({wMin.x, wMin.y + headerH}, {wMax.x, wMin.y + headerH},
                anim::colorAlpha(Palette::Border), 1.0f);

    // 顶部流光细线装饰
    dl->AddRectFilledMultiColor(
        {wMin.x + 18.0f, wMin.y},
        {wMax.x - 18.0f, wMin.y + 2.0f},
        anim::colorAlpha(Palette::AccentA, 0.90f),
        anim::colorAlpha(Palette::AccentB, 0.90f),
        anim::colorAlpha(Palette::AccentB, 0.90f),
        anim::colorAlpha(Palette::AccentA, 0.90f));

    // 左上角几何 Logo 徽章 + 标题
    ImVec2 emblemC{wMin.x + 26.0f, wMin.y + headerH * 0.5f};
    dl->AddCircleFilled(emblemC, 12.0f, anim::colorAlpha(Palette::AccentA, 0.18f), 24);
    dl->AddCircle(emblemC, 12.0f, anim::colorAlpha(Palette::AccentB, 0.75f), 24, 1.4f);
    dl->AddText({emblemC.x - 4.5f, emblemC.y - 8.0f}, anim::colorAlpha(Palette::TextPrimary), "S");
    dl->AddText({wMin.x + 48.0f, wMin.y + 15.0f}, anim::colorAlpha(Palette::TextPrimary),
                "STAR-LOVE");
    dl->AddText({wMin.x + 132.0f, wMin.y + 15.0f}, anim::colorAlpha(Palette::TextMuted),
                "|  Star-HV ABI v19  战术观测终端");

    // 顶栏右侧状态胶囊
    const bool hvOk = (ctx.hv && ctx.hv->isConnected());
    const bool gameOk = (ctx.watcher && ctx.watcher->isAttached());
    const bool mouseOk = (ctx.mouse && ctx.mouse->info().ready);
    ImGui::SetCursorScreenPos({wMin.x + rootWin->Size.x - 430.0f, wMin.y + 12.0f});
    statusPill("HV", hvOk ? "在线" : "离线", hvOk ? Palette::MintOk : Palette::CoralDanger);
    ImGui::SameLine(0.0f, 8.0f);
    statusPill("进程", gameOk ? "已附着" : "等待中", gameOk ? Palette::MintOk : Palette::AmberWarn);
    ImGui::SameLine(0.0f, 8.0f);
    statusPill("xHCI", mouseOk ? "物理鼠" : "回退", mouseOk ? Palette::AccentB : Palette::AmberWarn);

    // 主体下方双栏布局：左侧导航栏 (182px) + 右侧自适应页面
    auto cfg = config::ConfigManager::instance().snapshot();
    ImGui::SetCursorScreenPos({wMin.x, wMin.y + headerH});

    // ---- 左侧边栏 ----
    ImGui::PushStyleColor(ImGuiCol_ChildBg, Palette::SidebarBg);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f, 14.0f));
    ImGui::BeginChild("##NavSidebar", ImVec2(182.0f, rootWin->Size.y - headerH), false);
    {
        ImGuiWindow* sideWin = ImGui::GetCurrentWindow();
        ImDrawList* sideDl = sideWin->DrawList;
        sideDl->AddLine({sideWin->Pos.x + sideWin->Size.x - 1.0f, sideWin->Pos.y},
                        {sideWin->Pos.x + sideWin->Size.x - 1.0f, sideWin->Pos.y + sideWin->Size.y},
                        anim::colorAlpha(Palette::Border), 1.0f);

        ImGui::TextColored(Palette::TextMuted, "  功能导航");
        ImGui::Dummy({0.0f, 4.0f});

        static constexpr const char* kTabs[] = {
            "视觉与骨骼",
            "自瞄与拟人化",
            "扳机与雷达",
            "CR3 轮换根",
            "偏移与 Dumper",
            "系统与热键"
        };

        float targetCenterY = indicatorY_;
        for (int i = 0; i < 6; ++i) {
            bool isSel = (pendingTab_ == i);
            char idBuf[32];
            std::snprintf(idBuf, sizeof(idBuf), "##nav_%d", i);
            if (navTab(idBuf, i, kTabs[i], isSel, &targetCenterY)) {
                pendingTab_ = i;
            }
        }

        if (!indicatorInited_) {
            indicatorY_ = targetCenterY;
            indicatorInited_ = true;
        } else {
            indicatorY_ = ImLerp(indicatorY_, targetCenterY, anim::deltaStep(18.0f));
        }

        // 平滑滑动的左侧高亮发光指示条
        if (indicatorY_ > sideWin->Pos.y + 10.0f) {
            float barX = sideWin->Pos.x + 6.0f;
            sideDl->AddRectFilled({barX, indicatorY_ - 11.0f}, {barX + 3.5f, indicatorY_ + 11.0f},
                                  anim::colorAlpha(Palette::AccentB), 2.0f);
        }

        // 侧边栏底部快捷操作区
        float remainH = ImGui::GetContentRegionAvail().y;
        if (remainH > 96.0f) {
            ImGui::Dummy({0.0f, remainH - 94.0f});
        }
        ImGui::Separator();
        ImGui::Dummy({0.0f, 2.0f});
        if (actionButton("保存配置", {-1.0f, 32.0f}, true, false)) {
            if (config::ConfigManager::instance().saveToFile("config.json")) {
                toasts_.push("配置已保存至 config.json", ToastLevel::Success);
            } else {
                toasts_.push("写入 config.json 失败", ToastLevel::Error);
            }
        }
        if (actionButton("安全退出 [END]", {-1.0f, 30.0f}, false, true)) {
            if (ctx.shouldExit) ctx.shouldExit->store(true);
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();

    ImGui::SameLine(0.0f, 0.0f);

    // ---- 右侧内容画布（含淡入 + 8px 纵向平滑位移）----
    float slideOffsetY = (1.0f - pageAlpha_) * 8.0f;
    ImGui::PushStyleColor(ImGuiCol_ChildBg, Palette::WindowBg);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0f, 14.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, std::clamp(menuAlpha_ * pageAlpha_, 0.0f, 1.0f));
    ImGui::BeginChild("##PageBody", ImVec2(0.0f, rootWin->Size.y - headerH), false);
    {
        if (slideOffsetY > 0.1f) {
            ImGui::SetCursorPosY(ImGui::GetCursorPosY() + slideOffsetY);
        }
        switch (activeTab_) {
            case 0: drawEspPage(cfg); break;
            case 1: drawAimPage(cfg, ctx); break;
            case 2: drawTriggerRadarPage(cfg); break;
            case 3: drawCr3Page(ctx); break;
            case 4: drawDumperPage(ctx); break;
            case 5: drawSystemPage(cfg, ctx); break;
            default: break;
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();

    config::ConfigManager::instance().update(cfg);

    ImGui::End();
    ImGui::PopStyleVar();
}

void MenuUI::drawEspPage(config::AppConfig& cfg) {
    float colW = (ImGui::GetContentRegionAvail().x - 14.0f) * 0.5f;

    ImGui::BeginGroup();
    if (beginCard("透视开关与骨骼拓扑", "ESP", {colW, 0.0f})) {
        toggleSwitch("启用 ESP 总开关", "全局显示人物方框、骨骼与状态条", &cfg.esp.enabled);
        accentSliderFloat("最大显示距离", "超出该距离的目标自动淡出隐藏", &cfg.esp.maxDistance, 30.0f, 600.0f, "%.0f m");
        toggleSwitch("显示方框 (Box)", "绘制目标 2D 包围盒", &cfg.esp.showBoxes);
        toggleSwitch("四角边框样式", "开启为战术四角框，关闭为完整矩形", &cfg.esp.cornerBox);
        toggleSwitch("显示 20 关节骨骼", "实时读取 studiohdr 与 ent+0xDE0 计算上限", &cfg.esp.showSkeleton);
        toggleSwitch("尝试绘制脚趾连线", "受 ent+0xDE0 保护，未更新脚趾自动过滤", &cfg.esp.includeFootLinks);
        toggleSwitch("头部定位圆圈", "围绕 def_c_neckB 绘制自适应头圈", &cfg.esp.showHeadCircle);
        toggleSwitch("血量条 / 护盾条", "左侧生命条，右侧护甲分类着色条", &cfg.esp.showHealthBar);
        cfg.esp.showShieldBar = cfg.esp.showHealthBar;
        toggleSwitch("距离与队伍标签", "在方框上方显示距离与队伍/BOT标识", &cfg.esp.showDistance);
        cfg.esp.showTeamInfo = cfg.esp.showDistance;
        toggleSwitch("显示模型文件名 (.rmdl)", "框底附带资源模型名称", &cfg.esp.showModelName);
        toggleSwitch("准星、FOV 圆与射线", "中心准星、自瞄FOV圈及可选底部连线", &cfg.esp.showCrosshair);
        cfg.esp.showFovCircle = cfg.esp.showCrosshair;
        toggleSwitch("底部射线 (Snapline)", "屏幕底部中点连向目标脚底", &cfg.esp.showSnaplines);
        toggleSwitch("武器弹道 HUD 徽章", "展示实读手持武器弹速、重力倍率与手雷引信", &cfg.esp.showWeaponHud);
        toggleSwitch("动态预判提前点", "显示枪械远距重力下坠与移动提前准星落点", &cfg.esp.showPredictionPoint);
        toggleSwitch("高抛雷抛物线 (Sky-Nade)", "手持投掷物时实时描绘弧线、爆炸圈与高抛圈", &cfg.esp.showSkynadeArc);
    }
    endCard();
    ImGui::EndGroup();

    ImGui::SameLine(0.0f, 14.0f);

    ImGui::BeginGroup();
    espPreviewCard(cfg.esp, colW, 290.0f);
    ImGui::Dummy({0.0f, 4.0f});
    if (beginCard("线条样式与自定义配色", "STYLE", {colW, 0.0f})) {
        accentSliderFloat("方框线宽", "2D 边框描边粗细", &cfg.esp.boxThickness, 1.0f, 4.0f, "%.1f px");
        accentSliderFloat("骨骼线宽", "关节线段与头圈描边粗细", &cfg.esp.skeletonThickness, 1.0f, 4.0f, "%.1f px");
        colorSwatchField("敌对玩家主色", "PVP 真人目标边框与状态主题色", cfg.esp.enemyColor);
        colorSwatchField("靶场假人主色", "npc_dummie 训练假人边框颜色", cfg.esp.dummyColor);
        colorSwatchField("骨骼连线颜色", "骨架线段与头部圆圈颜色", cfg.esp.skeletonColor);
    }
    endCard();
    ImGui::EndGroup();
}

void MenuUI::drawAimPage(config::AppConfig& cfg, Context& ctx) {
    float colW = (ImGui::GetContentRegionAvail().x - 14.0f) * 0.5f;

    ImGui::BeginGroup();
    if (beginCard("目标锁定与弹道预判", "AIMBOT", {colW, 0.0f})) {
        toggleSwitch("启用自瞄 (Aimbot)", "按住热键时平滑趋近最近有效骨骼", &cfg.aimbot.enabled);
        toggleSwitch("xHCI 硬件物理鼠注入", "通过 Hypervisor 劫持帧直接移动，拒绝软件钩子", &cfg.aimbot.useHardwareMouse);

        if (ctx.mouse) {
            auto mi = ctx.mouse->info();
            if (actionButton("重扫物理鼠标设备", {-1.0f, 30.0f}, false, false)) {
                if (ctx.mouse->initialize()) {
                    toasts_.push("已锁定物理鼠标设备", ToastLevel::Success);
                } else {
                    toasts_.push("未找到可接管鼠标，已回退 SendInput", ToastLevel::Warning);
                }
            }
            ImGui::TextDisabled("设备状态: %s", mi.lastStatus.c_str());
        }

        ImGui::TextColored(Palette::TextMuted, "瞄准优先关节");
        const char* bones[] = {"头部 (def_c_neckB)", "颈部 (def_c_neckA)", "上胸 (def_c_spineC)", "骨盆 (def_c_hip)"};
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::Combo("##aimBone", &cfg.aimbot.targetBone, bones, 4);
        keySelectorCombo("自瞄激活热键", cfg.aimbot.aimKey);

        accentSliderFloat("FOV 触发范围", "屏幕准星周围可锁敌视角半径", &cfg.aimbot.fovDegrees, 1.0f, 35.0f, "%.1f°");
        accentSliderFloat("跟踪平滑系数", "数值越大跟枪越柔和自然", &cfg.aimbot.smooth, 1.5f, 20.0f, "%.1f");
        accentSliderFloat("单帧最大步进", "限制单次注入像素上限避免抽搐", &cfg.aimbot.maxStepPx, 4.0f, 60.0f, "%.0f px");
        accentSliderFloat("有效锁敌距离", "超出该距离不再主动拉枪", &cfg.aimbot.maxDistance, 20.0f, 400.0f, "%.0f m");
        toggleSwitch("忽略倒地目标", "跳过 m_bleedoutState > 0 倒地玩家", &cfg.aimbot.ignoreKnocked);
    }
    endCard();
    ImGui::EndGroup();

    ImGui::SameLine(0.0f, 14.0f);

    ImGui::BeginGroup();
    if (beginCard("自动弹道预判与仿生模型", "BALLISTICS & HUMANIZER", {colW, 0.0f})) {
        toggleSwitch("启用弹道动态预判", "结合距离、重力下坠与目标速度计算提前点", &cfg.aimbot.predictVelocity);
        if (cfg.aimbot.predictVelocity) {
            toggleSwitch("自动读取武器弹道 (CWeaponX)", "直接从手持武器内存实时读取初速与重力倍率", &cfg.aimbot.autoWeaponBallistics);
            if (!cfg.aimbot.autoWeaponBallistics) {
                accentSliderFloat("手动武器弹速", "用于手动计算飞行时间 (units/s)", &cfg.aimbot.projectileSpeed, 5000.0f, 45000.0f, "%.0f");
            }
        }
        toggleSwitch("启用仿生人类化", "模拟真实人手反应延迟、微颤与过冲收敛", &cfg.humanizer.enabled);
        if (cfg.humanizer.enabled) {
            accentSliderFloat("切目标反应延迟", "切换新目标前的生理响应停留时间", &cfg.humanizer.reactionDelayMs, 0.0f, 220.0f, "%.0f ms");
            accentSliderFloat("生理微颤幅度", "手腕微小高频抖动振幅", &cfg.humanizer.tremorAmplitude, 0.0f, 2.0f, "%.2f px");
            accentSliderFloat("满意点偏置", "允许在靶点极小邻域自然收枪停顿", &cfg.humanizer.satisficingBias, 0.0f, 1.0f, "%.2f");
            accentSliderFloat("速度随机波动", "不同帧之间的推杆速率自然起伏", &cfg.humanizer.speedVariability, 0.0f, 0.30f, "%.2f");
        }
    }
    endCard();
    ImGui::Dummy({0.0f, 4.0f});
    if (beginCard("高抛雷弹道引擎", "SKY-NADE", {colW, 0.0f})) {
        toggleSwitch("启用 Sky-Nade 高抛计算", "对齐 0x01F7BCFA 俯仰偏移并自适应融丝被动", &cfg.aimbot.skynadeEnabled);
        if (cfg.aimbot.skynadeEnabled) {
            toggleSwitch("手持手雷自动抬枪辅助", "按住高抛热键时平滑拉枪至 Sky-Nade 仰角", &cfg.aimbot.skynadeAimAssist);
            toggleSwitch("优先高抛陡角 (High-Lob)", "过掩体/铁盾从头顶空爆坠落；关闭则低抛直投", &cfg.aimbot.skynadePreferHighLob);
            if (cfg.aimbot.skynadeAimAssist) {
                keySelectorCombo("高抛辅助激活热键", cfg.aimbot.skynadeAimKey);
            }
        }
    }
    endCard();
    ImGui::EndGroup();
}

void MenuUI::drawTriggerRadarPage(config::AppConfig& cfg) {
    float colW = (ImGui::GetContentRegionAvail().x - 14.0f) * 0.5f;

    ImGui::BeginGroup();
    if (beginCard("骨骼线段射线自动扳机", "TRIGGER", {colW, 0.0f})) {
        toggleSwitch("启用自动扳机", "当准星精准落入骨骼连线判定半径内自动开火", &cfg.trigger.enabled);
        toggleSwitch("使用 xHCI 硬件左键点击", "硬件帧级触发左键按压与松开", &cfg.trigger.useHardwareMouse);
        keySelectorCombo("扳机按住热键", cfg.trigger.triggerKey);
        accentSliderFloat("骨骼判定半径", "准星距骨骼线段像素阈值", &cfg.trigger.hitRadiusPx, 2.0f, 28.0f, "%.1f px");
        accentSliderInt("触发前延迟 (ms)", "瞄准进入判定区后的稳枪确认时间", &cfg.trigger.delayBeforeMs, 0, 150);
        accentSliderInt("连射冷却间隔 (ms)", "单次自动击发后的最短间隔", &cfg.trigger.cooldownMs, 40, 500);
        accentSliderFloat("扳机最大距离", "有效判定距离上限", &cfg.trigger.maxDistance, 10.0f, 300.0f, "%.0f m");
    }
    endCard();
    ImGui::EndGroup();

    ImGui::SameLine(0.0f, 14.0f);

    ImGui::BeginGroup();
    if (beginCard("2D 战术旋转小地图雷达", "RADAR", {colW, 0.0f})) {
        toggleSwitch("显示 2D 小地图雷达", "以本地视角朝向为基准实时旋转绘制周边目标", &cfg.radar.enabled);
        accentSliderFloat("雷达扫描半径", "雷达边缘对应的实际米数范围", &cfg.radar.rangeMeters, 30.0f, 300.0f, "%.0f m");
        accentSliderFloat("雷达面板尺寸", "覆盖层雷达窗口边长 (px)", &cfg.radar.size, 120.0f, 360.0f, "%.0f px");
        accentSliderFloat("背景不透明度", "调整雷达圆盘底色透光度", &cfg.radar.bgAlpha, 0.2f, 1.0f, "%.2f");
    }
    endCard();
    ImGui::EndGroup();
}

void MenuUI::drawCr3Page(Context& ctx) {
    if (!ctx.cr3 || !ctx.watcher) {
        ImGui::TextDisabled("核心组件未就绪");
        return;
    }

    auto info = ctx.cr3->info();
    auto diag = ctx.cr3->diagnostics();
    auto pe = ctx.watcher->peInfo();
    float colW = (ImGui::GetContentRegionAvail().x - 14.0f) * 0.5f;

    ImGui::BeginGroup();
    if (beginCard("Shadow CR3 隔离监视", diag.usingShadowCr3 ? "SHADOW" : "STATIC", {colW, 0.0f})) {
        ImGui::Text("目标进程: %s (PID=%llu)", info.imageName.c_str(), static_cast<unsigned long long>(info.pid));
        ImGui::Text("模块基址: 0x%llX   镜像大小: 0x%X", static_cast<unsigned long long>(info.baseAddress), pe.sizeOfImage);
        ImGui::Text("PE 时间戳: 0x%08X", pe.timeDateStamp);
        ImGui::Separator();
        ImGui::TextColored(diag.usingShadowCr3 ? Palette::MintOk : Palette::AmberWarn,
                           "当前活动 CR3: 0x%llX (%s)",
                           static_cast<unsigned long long>(diag.activeCr3),
                           diag.usingShadowCr3 ? "Shadow CR3" : "Static DTB");
        ImGui::TextColored(Palette::TextMuted, "静态 DTB CR3: 0x%llX",
                           static_cast<unsigned long long>(diag.staticCr3));
        ImGui::Text("轮换热切次数: %u    拦截窗口: %u", diag.rotationCount, diag.trackWindows);
        ImGui::TextWrapped("状态事件: %s", diag.lastEvent.c_str());
        ImGui::Dummy({0.0f, 4.0f});

        if (actionButton("重捕硬件影子 CR3 (160ms)", {-1.0f, 32.0f}, true, false)) {
            if (ctx.cr3->captureShadowCr3(16, 160)) {
                toasts_.push("硬件追踪窗口已刷新有效 CR3", ToastLevel::Success);
            } else {
                toasts_.push("追踪窗口未检测到新 CR3", ToastLevel::Warning);
            }
        }
        if (actionButton("强制校验并热切换根", {-1.0f, 32.0f}, false, false)) {
            if (ctx.cr3->revalidateOrRotate(true, true, 100)) {
                toasts_.push("CR3 校验与热切换完成", ToastLevel::Success);
            } else {
                toasts_.push("当前目标页表校验失败", ToastLevel::Error);
            }
        }
    }
    endCard();
    ImGui::EndGroup();

    ImGui::SameLine(0.0f, 14.0f);

    ImGui::BeginGroup();
    if (beginCard("硬件观测候选池 & 扫描遥测", "TELEMETRY", {colW, 0.0f})) {
        ImGui::TextColored(Palette::TextMuted, "observed_cr3[4] 观测队列:");
        for (size_t i = 0; i < diag.observedCr3.size(); ++i) {
            bool isActive = (diag.observedCr3[i] != 0 && diag.observedCr3[i] == diag.activeCr3);
            ImGui::TextColored(isActive ? Palette::AccentB : Palette::TextPrimary,
                               "  [%zu] 0x%llX %s", i,
                               static_cast<unsigned long long>(diag.observedCr3[i]),
                               isActive ? "<-- ACTIVE" : "");
        }
        if (ctx.mem) {
            ImGui::Separator();
            ImGui::Text("Star-HV 单次读计数: %llu", static_cast<unsigned long long>(ctx.mem->totalReads()));
            ImGui::Text("Star-HV Batch 往返: %llu", static_cast<unsigned long long>(ctx.mem->totalBatchCalls()));
        }
        if (ctx.snap) {
            ImGui::Separator();
            ImGui::Text("当前地图: %s", ctx.snap->levelName.empty() ? "-" : ctx.snap->levelName.c_str());
            ImGui::Text("扫描耗时: %.2f ms   非空槽位: %zu", ctx.snap->scanMs, ctx.snap->nonNullSlots);
            ImGui::Text("缓存模型: %zu      活跃目标: %zu", ctx.snap->cachedModels, ctx.snap->entities.size());
        }
    }
    endCard();
    ImGui::EndGroup();
}

void MenuUI::drawDumperPage(Context& ctx) {
    if (!ctx.mem || !ctx.watcher || !ctx.watcher->isAttached()) {
        if (beginCard("偏移与 PE 转储引擎", "DUMPER", {0.0f, 0.0f})) {
            ImGui::TextColored(Palette::AmberWarn, "请等待目标游戏 r5apex_dx12.exe 附着完成后执行扫描与导出。");
        }
        endCard();
        return;
    }

    if (beginCard("异步特征码 + NetVar + PE 转储流水线", "ASYNC WORKER", {0.0f, 0.0f})) {
        const bool busy = dumpBusy_.load();
        if (busy) ImGui::BeginDisabled();

        if (actionButton("自动特征码 + NetVar + 骨骼 Dump", {270.0f, 34.0f}, true, false)) {
            if (dumpWorker_.joinable()) dumpWorker_.join();
            dumpBusy_.store(true);
            {
                std::lock_guard<std::mutex> lk(dumpMutex_);
                dumpActionMsg_ = "正在后台扫描远程节区与 packed studiohdr_t，请稍候...";
            }
            auto peCopy = ctx.watcher->peInfo();
            auto* memPtr = ctx.mem;
            dumpWorker_ = std::thread([this, memPtr, peCopy]() {
                auto rep = dumper::OffsetDumper::run(*memPtr, peCopy, true);
                {
                    std::lock_guard<std::mutex> lk(dumpMutex_);
                    lastDump_ = std::move(rep);
                    hasDumpReport_ = true;
                    dumpActionMsg_ = lastDump_.summaryMessage;
                }
                dumpBusy_.store(false);
            });
            toasts_.push("已启动后台 Dumper 扫描任务", ToastLevel::Info);
        }
        ImGui::SameLine(0.0f, 10.0f);
        if (actionButton("导出偏移 (JSON / HPP / 骨骼)", {260.0f, 34.0f}, false, false)) {
            dumper::OffsetDumpReport repCopy;
            bool needScan = false;
            {
                std::lock_guard<std::mutex> lk(dumpMutex_);
                needScan = !hasDumpReport_;
                if (!needScan) repCopy = lastDump_;
            }
            if (needScan) {
                if (dumpWorker_.joinable()) dumpWorker_.join();
                dumpBusy_.store(true);
                auto peCopy = ctx.watcher->peInfo();
                auto* memPtr = ctx.mem;
                dumpWorker_ = std::thread([this, memPtr, peCopy]() {
                    auto rep = dumper::OffsetDumper::run(*memPtr, peCopy, true);
                    game::OffsetStore::instance().set(rep.table);
                    bool ok1 = game::OffsetStore::instance().saveToJson("offsets.json");
                    bool ok2 = dumper::OffsetDumper::exportCppHeader(rep, "dumped_offsets.hpp");
                    bool ok3 = dumper::OffsetDumper::exportModelsJson(rep, "studio_bones.json");
                    std::lock_guard<std::mutex> lk(dumpMutex_);
                    lastDump_ = std::move(rep);
                    hasDumpReport_ = true;
                    dumpActionMsg_ = (ok1 && ok2 && ok3)
                                         ? "已热应用并导出 offsets.json / dumped_offsets.hpp / studio_bones.json"
                                         : "部分导出文件写入失败";
                    dumpBusy_.store(false);
                });
                toasts_.push("正在后台运行偏移提取并导出...", ToastLevel::Info);
            } else {
                game::OffsetStore::instance().set(repCopy.table);
                bool ok1 = game::OffsetStore::instance().saveToJson("offsets.json");
                bool ok2 = dumper::OffsetDumper::exportCppHeader(repCopy, "dumped_offsets.hpp");
                bool ok3 = dumper::OffsetDumper::exportModelsJson(repCopy, "studio_bones.json");
                std::lock_guard<std::mutex> lk(dumpMutex_);
                dumpActionMsg_ = (ok1 && ok2 && ok3)
                                     ? "已热应用并导出 offsets.json / dumped_offsets.hpp / studio_bones.json"
                                     : "部分导出文件写入失败";
                toasts_.push(dumpActionMsg_, (ok1 && ok2 && ok3) ? ToastLevel::Success : ToastLevel::Warning);
            }
        }
        ImGui::SameLine(0.0f, 10.0f);
        if (actionButton("转储 PE 镜像", {130.0f, 34.0f}, false, false)) {
            if (dumpWorker_.joinable()) dumpWorker_.join();
            dumpBusy_.store(true);
            {
                std::lock_guard<std::mutex> lk(dumpMutex_);
                dumpActionMsg_ = "正在后台导出完整平铺 PE 镜像 -> r5apex_dx12_dump.bin...";
            }
            auto peCopy = ctx.watcher->peInfo();
            auto* memPtr = ctx.mem;
            dumpWorker_ = std::thread([this, memPtr, peCopy]() {
                auto res = dumper::PeDumper::dumpModuleToDisk(*memPtr, peCopy, "r5apex_dx12_dump.bin");
                std::lock_guard<std::mutex> lk(dumpMutex_);
                dumpActionMsg_ = res.message;
                dumpBusy_.store(false);
            });
            toasts_.push("已启动后台 234MB PE 镜像转储", ToastLevel::Info);
        }

        if (busy) ImGui::EndDisabled();

        std::string msgCopy;
        bool hasRep = false;
        dumper::OffsetDumpReport repView;
        {
            std::lock_guard<std::mutex> lk(dumpMutex_);
            msgCopy = dumpActionMsg_;
            hasRep = hasDumpReport_;
            if (hasRep) repView = lastDump_;
        }

        if (!msgCopy.empty()) {
            ImGui::TextColored(Palette::AccentB, "%s", msgCopy.c_str());
        }

        ImGui::Separator();
        if (hasRep) {
            if (ImGui::BeginTable("##DumpEntries", 4,
                                  ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY,
                                  ImVec2(0.0f, 310.0f))) {
                ImGui::TableSetupColumn("名称");
                ImGui::TableSetupColumn("偏移值");
                ImGui::TableSetupColumn("状态");
                ImGui::TableSetupColumn("提取来源");
                ImGui::TableHeadersRow();
                for (const auto& e : repView.entries) {
                    ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0); ImGui::TextUnformatted(e.name.c_str());
                    ImGui::TableSetColumnIndex(1); ImGui::Text("0x%llX", static_cast<unsigned long long>(e.value));
                    ImGui::TableSetColumnIndex(2);
                    ImGui::TextColored(e.verified ? Palette::MintOk : Palette::AmberWarn,
                                       "%s", e.verified ? "VERIFIED" : "FALLBACK");
                    ImGui::TableSetColumnIndex(3); ImGui::TextUnformatted(e.source.c_str());
                }
                ImGui::EndTable();
            }
        } else {
            auto t = game::OffsetStore::instance().snapshot();
            ImGui::TextColored(Palette::TextMuted, "当前已加载偏移快照:");
            ImGui::BulletText("LOCAL_PLAYER        = 0x%llX", static_cast<unsigned long long>(t.localPlayer));
            ImGui::BulletText("ENTITY_LIST         = 0x%llX", static_cast<unsigned long long>(t.entityList));
            ImGui::BulletText("VIEW_RENDER         = 0x%llX  (VIEW_MATRIX = 0x%llX)",
                              static_cast<unsigned long long>(t.viewRender),
                              static_cast<unsigned long long>(t.viewMatrix));
            ImGui::BulletText("LEVEL_NAME          = 0x%llX", static_cast<unsigned long long>(t.levelName));
            ImGui::BulletText("ENT_BONE_MAX_COMP   = 0x%llX  (ENT_BONE_OBJ = 0x%llX)",
                              static_cast<unsigned long long>(t.entBoneMaxComputed),
                              static_cast<unsigned long long>(t.entBoneObj));
        }
    }
    endCard();
}

void MenuUI::drawSystemPage(config::AppConfig& cfg, Context& ctx) {
    float colW = (ImGui::GetContentRegionAvail().x - 14.0f) * 0.5f;

    ImGui::BeginGroup();
    if (beginCard("采集行为与渲染同步", "ENGINE", {colW, 0.0f})) {
        toggleSwitch("包含靶场假人 (npc_dummie)", "离线与靶场模式展示并锁定训练假人", &cfg.system.includeDummies);
        toggleSwitch("显示同队队友", "同时展示友军方框与骨骼信息", &cfg.system.includeTeammates);
        toggleSwitch("studiohdr_t 动态跨模型骨骼", "按模型名自动解析 20 关节，彻底兼容所有传奇", &cfg.system.useDynamicStudioBones);
        toggleSwitch("ViewMatrix 滞后平滑滤波", "建议保持关闭以获得零延迟当帧直读投影", &cfg.system.useSmoothedMatrix);
        accentSliderInt("覆盖层帧率上限", "控制 DX11 Overlay 提交刷新率 (FPS)", &cfg.system.overlayFpsLimit, 60, 240);
    }
    endCard();
    ImGui::EndGroup();

    ImGui::SameLine(0.0f, 14.0f);

    ImGui::BeginGroup();
    if (beginCard("热键绑定与配置管理", "CONFIG", {colW, 0.0f})) {
        keySelectorCombo("菜单显示 / 隐藏热键", cfg.system.menuToggleKey);
        keySelectorCombo("ESP 一键开关热键", cfg.system.espToggleKey);
        keySelectorCombo("安全卸载退出热键", cfg.system.unloadKey);

        ImGui::Dummy({0.0f, 6.0f});
        if (actionButton("保存当前配置到 config.json", {-1.0f, 34.0f}, true, false)) {
            if (config::ConfigManager::instance().saveToFile("config.json")) {
                toasts_.push("已保存配置至 config.json", ToastLevel::Success);
            } else {
                toasts_.push("保存 config.json 失败", ToastLevel::Error);
            }
        }
        if (actionButton("从磁盘重新加载配置", {-1.0f, 32.0f}, false, false)) {
            if (config::ConfigManager::instance().loadFromFile("config.json")) {
                cfg = config::ConfigManager::instance().snapshot();
                toasts_.push("已从 config.json 重新加载配置", ToastLevel::Info);
            } else {
                toasts_.push("未找到或无法解析 config.json", ToastLevel::Warning);
            }
        }
        if (actionButton("恢复出厂推荐默认参数", {-1.0f, 32.0f}, false, false)) {
            cfg = config::AppConfig{};
            toasts_.push("已重置为推荐默认参数（零延迟+安全骨骼）", ToastLevel::Info);
        }
        if (actionButton("安全卸载退出 Star-Love", {-1.0f, 32.0f}, false, true)) {
            if (ctx.shouldExit) ctx.shouldExit->store(true);
        }
    }
    endCard();
    ImGui::EndGroup();
}

} // namespace star::ui
