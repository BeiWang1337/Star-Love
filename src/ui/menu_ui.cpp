#include "ui/menu_ui.hpp"
#include "game/offsets.hpp"
#include "imgui.h"
#include "input/hotkey_manager.hpp"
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
    if (ImGui::BeginCombo(label, cur.c_str())) {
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
    if (!menuOpen) return;

    ImGui::SetNextWindowSize(ImVec2(780.0f, 520.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2(140.0f, 90.0f), ImGuiCond_FirstUseEver);

    if (!ImGui::Begin("Star-Love | Star-HV ABI v19 全功能底座", nullptr,
                      ImGuiWindowFlags_NoCollapse)) {
        ImGui::End();
        return;
    }

    auto cfg = config::ConfigManager::instance().snapshot();
    bool cfgDirty = false;

    // 左侧导航栏
    ImGui::BeginChild("##NavSidebar", ImVec2(155.0f, 0.0f), true);
    const char* tabs[] = {
        "ESP 与骨骼",
        "自瞄与拟人化",
        "扳机与雷达",
        "CR3 轮换根",
        "Dumper 工具",
        "系统与配置"
    };
    for (int i = 0; i < 6; ++i) {
        bool selected = (activeTab_ == i);
        if (selected) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.22f, 0.42f, 0.68f, 1.0f));
        }
        if (ImGui::Button(tabs[i], ImVec2(-1.0f, 36.0f))) {
            activeTab_ = i;
        }
        if (selected) ImGui::PopStyleColor();
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::TextDisabled("连接状态");
    ImGui::TextColored(ctx.hv && ctx.hv->isConnected() ? ImVec4(0.35f, 0.92f, 0.50f, 1.0f)
                                                       : ImVec4(0.95f, 0.35f, 0.35f, 1.0f),
                       "Star-HV: %s", (ctx.hv && ctx.hv->isConnected()) ? "在线" : "未连接");
    ImGui::TextColored(ctx.watcher && ctx.watcher->isAttached() ? ImVec4(0.35f, 0.92f, 0.50f, 1.0f)
                                                                : ImVec4(0.95f, 0.72f, 0.30f, 1.0f),
                       "游戏: %s", (ctx.watcher && ctx.watcher->isAttached()) ? "已附着" : "等待中");
    if (ctx.mouse) {
        auto mi = ctx.mouse->info();
        ImGui::TextColored(mi.ready ? ImVec4(0.35f, 0.92f, 0.50f, 1.0f)
                                    : ImVec4(0.95f, 0.72f, 0.30f, 1.0f),
                           "xHCI 鼠: %s", mi.ready ? "就绪" : "回退模式");
    }
    ImGui::EndChild();

    ImGui::SameLine();

    // 右侧功能页区域
    ImGui::BeginChild("##PageBody", ImVec2(0.0f, 0.0f), true);
    auto before = cfg;
    switch (activeTab_) {
        case 0: drawEspPage(cfg); break;
        case 1: drawAimPage(cfg, ctx); break;
        case 2: drawTriggerRadarPage(cfg); break;
        case 3: drawCr3Page(ctx); break;
        case 4: drawDumperPage(ctx); break;
        case 5: drawSystemPage(cfg, ctx); break;
        default: break;
    }
    (void)before;
    cfgDirty = true;
    ImGui::EndChild();

    if (cfgDirty) {
        config::ConfigManager::instance().update(cfg);
    }

    ImGui::End();
}

void MenuUI::drawEspPage(config::AppConfig& cfg) {
    ImGui::TextColored(ImVec4(0.45f, 0.78f, 1.0f, 1.0f), "ESP 透视与 20 关节骨骼");
    ImGui::Separator();

    ImGui::Checkbox("启用 ESP 总开关", &cfg.esp.enabled);
    ImGui::SliderFloat("最大显示距离 (m)", &cfg.esp.maxDistance, 30.0f, 600.0f, "%.0f m");

    ImGui::TextDisabled("提示：默认绘制 17 段核心骨骼，避免假人/远距 LOD 停更的脚趾骨拉伸");
    ImGui::Columns(2, nullptr, false);
    ImGui::Checkbox("显示方框 (Box)", &cfg.esp.showBoxes);
    ImGui::Checkbox("使用四角框 (Corner)", &cfg.esp.cornerBox);
    ImGui::Checkbox("显示骨骼 (Skeleton)", &cfg.esp.showSkeleton);
    ImGui::Checkbox("尝试绘制脚趾连线 (19段)", &cfg.esp.includeFootLinks);
    ImGui::Checkbox("显示头部圆圈", &cfg.esp.showHeadCircle);
    ImGui::Checkbox("显示血量条", &cfg.esp.showHealthBar);
    ImGui::NextColumn();
    ImGui::Checkbox("显示护盾条", &cfg.esp.showShieldBar);
    ImGui::Checkbox("显示距离", &cfg.esp.showDistance);
    ImGui::Checkbox("显示队伍编号", &cfg.esp.showTeamInfo);
    ImGui::Checkbox("显示模型文件名 (.rmdl)", &cfg.esp.showModelName);
    ImGui::Checkbox("显示底部射线 (Snapline)", &cfg.esp.showSnaplines);
    ImGui::Checkbox("显示准星与 FOV 圆", &cfg.esp.showCrosshair);
    cfg.esp.showFovCircle = cfg.esp.showCrosshair;
    ImGui::Columns(1);

    ImGui::Separator();
    ImGui::SliderFloat("方框线宽", &cfg.esp.boxThickness, 1.0f, 4.0f, "%.1f");
    ImGui::SliderFloat("骨骼线宽", &cfg.esp.skeletonThickness, 1.0f, 4.0f, "%.1f");
    ImGui::ColorEdit4("敌对玩家颜色", cfg.esp.enemyColor.data(), ImGuiColorEditFlags_NoInputs);
    ImGui::SameLine();
    ImGui::ColorEdit4("假人颜色", cfg.esp.dummyColor.data(), ImGuiColorEditFlags_NoInputs);
    ImGui::SameLine();
    ImGui::ColorEdit4("骨骼颜色", cfg.esp.skeletonColor.data(), ImGuiColorEditFlags_NoInputs);
}

void MenuUI::drawAimPage(config::AppConfig& cfg, Context& ctx) {
    ImGui::TextColored(ImVec4(0.45f, 0.78f, 1.0f, 1.0f), "Aimbot 与仿生拟人化");
    ImGui::Separator();

    ImGui::Checkbox("启用自瞄 (Aimbot)", &cfg.aimbot.enabled);
    ImGui::Checkbox("优先 Star-HV xHCI 硬件鼠标注入", &cfg.aimbot.useHardwareMouse);
    if (ctx.mouse) {
        auto mi = ctx.mouse->info();
        ImGui::SameLine();
        if (ImGui::Button("重扫物理鼠标")) {
            ctx.mouse->initialize();
        }
        ImGui::TextDisabled("鼠标状态: %s", mi.lastStatus.c_str());
    }

    const char* bones[] = {"头部 (def_c_neckB)", "颈部 (def_c_neckA)", "上胸 (def_c_spineC)", "骨盆 (def_c_hip)"};
    ImGui::Combo("瞄准部位", &cfg.aimbot.targetBone, bones, 4);
    keySelectorCombo("自瞄按住热键", cfg.aimbot.aimKey);

    ImGui::SliderFloat("FOV 范围 (度)", &cfg.aimbot.fovDegrees, 1.0f, 35.0f, "%.1f°");
    ImGui::SliderFloat("平滑系数 (Smooth)", &cfg.aimbot.smooth, 1.5f, 20.0f, "%.1f");
    ImGui::SliderFloat("单步像素上限", &cfg.aimbot.maxStepPx, 4.0f, 60.0f, "%.0f px");
    ImGui::SliderFloat("最大锁敌距离 (m)", &cfg.aimbot.maxDistance, 20.0f, 400.0f, "%.0f m");
    ImGui::Checkbox("启用目标速度预判", &cfg.aimbot.predictVelocity);
    if (cfg.aimbot.predictVelocity) {
        ImGui::SliderFloat("预估弹速 (units/s)", &cfg.aimbot.projectileSpeed, 10000.0f, 45000.0f, "%.0f");
    }

    ImGui::Separator();
    ImGui::TextColored(ImVec4(0.45f, 0.78f, 1.0f, 1.0f), "拟人化曲线参数");
    ImGui::Checkbox("启用仿生人类化", &cfg.humanizer.enabled);
    if (cfg.humanizer.enabled) {
        ImGui::SliderFloat("切目标反应延迟 (ms)", &cfg.humanizer.reactionDelayMs, 0.0f, 220.0f, "%.0f ms");
        ImGui::SliderFloat("生理手抖幅度", &cfg.humanizer.tremorAmplitude, 0.0f, 2.0f, "%.2f");
        ImGui::SliderFloat("满意度偏置强度", &cfg.humanizer.satisficingBias, 0.0f, 1.0f, "%.2f");
        ImGui::SliderFloat("速度随机波动", &cfg.humanizer.speedVariability, 0.0f, 0.30f, "%.2f");
    }
}

void MenuUI::drawTriggerRadarPage(config::AppConfig& cfg) {
    ImGui::TextColored(ImVec4(0.45f, 0.78f, 1.0f, 1.0f), "骨骼线段自动扳机");
    ImGui::Separator();
    ImGui::Checkbox("启用自动扳机 (Triggerbot)", &cfg.trigger.enabled);
    ImGui::Checkbox("使用 xHCI 硬件点击", &cfg.trigger.useHardwareMouse);
    keySelectorCombo("扳机按住热键", cfg.trigger.triggerKey);
    ImGui::SliderFloat("骨骼判定半径 (px)", &cfg.trigger.hitRadiusPx, 2.0f, 28.0f, "%.1f px");
    ImGui::SliderInt("触发前延迟 (ms)", &cfg.trigger.delayBeforeMs, 0, 150);
    ImGui::SliderInt("连续射击冷却 (ms)", &cfg.trigger.cooldownMs, 40, 500);
    ImGui::SliderFloat("扳机有效距离 (m)", &cfg.trigger.maxDistance, 10.0f, 300.0f, "%.0f m");

    ImGui::Spacing();
    ImGui::TextColored(ImVec4(0.45f, 0.78f, 1.0f, 1.0f), "2D 旋转小地图雷达");
    ImGui::Separator();
    ImGui::Checkbox("显示 2D 雷达窗口", &cfg.radar.enabled);
    ImGui::SliderFloat("雷达扫描半径 (m)", &cfg.radar.rangeMeters, 30.0f, 300.0f, "%.0f m");
    ImGui::SliderFloat("雷达窗口尺寸 (px)", &cfg.radar.size, 120.0f, 360.0f, "%.0f px");
    ImGui::SliderFloat("背景透明度", &cfg.radar.bgAlpha, 0.2f, 1.0f, "%.2f");
}

void MenuUI::drawCr3Page(Context& ctx) {
    ImGui::TextColored(ImVec4(0.45f, 0.78f, 1.0f, 1.0f), "Shadow CR3 轮换根监控与内存统计");
    ImGui::Separator();

    if (!ctx.cr3 || !ctx.watcher) {
        ImGui::TextDisabled("核心组件未就绪");
        return;
    }

    auto info = ctx.cr3->info();
    auto diag = ctx.cr3->diagnostics();
    auto pe = ctx.watcher->peInfo();

    ImGui::Text("目标进程: %s (PID=%llu)", info.imageName.c_str(), static_cast<unsigned long long>(info.pid));
    ImGui::Text("模块基址: 0x%llX  镜像大小: 0x%X  PE时间戳: 0x%08X",
                static_cast<unsigned long long>(info.baseAddress),
                pe.sizeOfImage, pe.timeDateStamp);
    ImGui::Text("当前活动 CR3: 0x%llX (%s)",
                static_cast<unsigned long long>(diag.activeCr3),
                diag.usingShadowCr3 ? "Shadow CR3" : "Static DTB");
    ImGui::Text("静态 DTB CR3: 0x%llX", static_cast<unsigned long long>(diag.staticCr3));

    ImGui::Text("硬件观测根 observed_cr3[4]:");
    for (size_t i = 0; i < diag.observedCr3.size(); ++i) {
        ImGui::BulletText("[%zu] 0x%llX", i, static_cast<unsigned long long>(diag.observedCr3[i]));
    }
    ImGui::Text("轮换切换次数: %u   追踪窗口触发: %u", diag.rotationCount, diag.trackWindows);
    ImGui::TextWrapped("最近状态: %s", diag.lastEvent.c_str());

    if (ImGui::Button("开启 CR3 硬件拦截窗口 (重捕轮换根)")) {
        ctx.cr3->captureShadowCr3(16, 250);
    }
    ImGui::SameLine();
    if (ImGui::Button("立即校验并热切 CR3")) {
        ctx.cr3->revalidateOrRotate();
    }

    if (ctx.mem) {
        ImGui::Separator();
        ImGui::Text("Star-HV 内存 IO 统计: 单次读=%llu   Batch 往返=%llu",
                    static_cast<unsigned long long>(ctx.mem->totalReads()),
                    static_cast<unsigned long long>(ctx.mem->totalBatchCalls()));
    }

    if (ctx.snap) {
        ImGui::Text("地图: %s  扫描耗时: %.2f ms  非空槽位: %zu  缓存模型: %zu  活跃目标: %zu",
                    ctx.snap->levelName.c_str(), ctx.snap->scanMs,
                    ctx.snap->nonNullSlots, ctx.snap->cachedModels, ctx.snap->entities.size());
    }
}

void MenuUI::drawDumperPage(Context& ctx) {
    ImGui::TextColored(ImVec4(0.45f, 0.78f, 1.0f, 1.0f), "在线/离线 偏移 & PE Dumper");
    ImGui::Separator();

    if (!ctx.mem || !ctx.watcher || !ctx.watcher->isAttached()) {
        ImGui::TextColored(ImVec4(0.95f, 0.6f, 0.2f, 1.0f), "请等待游戏进程附着后再执行扫描导出。");
        return;
    }

    const bool busy = dumpBusy_.load();
    if (busy) ImGui::BeginDisabled();

    if (ImGui::Button("运行自动特征码 + NetVar + 模型骨骼 Dump")) {
        if (dumpWorker_.joinable()) dumpWorker_.join();
        dumpBusy_.store(true);
        {
            std::lock_guard<std::mutex> lk(dumpMutex_);
            dumpActionMsg_ = "正在后台读取远程节区与骨骼，请稍候...";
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
    }
    ImGui::SameLine();
    if (ImGui::Button("导出当前偏移 -> offsets.json & dumped_offsets.hpp")) {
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
                                     ? "已热应用偏移并导出 offsets.json / dumped_offsets.hpp / studio_bones.json"
                                     : "部分导出文件写入失败";
                dumpBusy_.store(false);
            });
        } else {
            game::OffsetStore::instance().set(repCopy.table);
            bool ok1 = game::OffsetStore::instance().saveToJson("offsets.json");
            bool ok2 = dumper::OffsetDumper::exportCppHeader(repCopy, "dumped_offsets.hpp");
            bool ok3 = dumper::OffsetDumper::exportModelsJson(repCopy, "studio_bones.json");
            std::lock_guard<std::mutex> lk(dumpMutex_);
            dumpActionMsg_ = (ok1 && ok2 && ok3)
                                 ? "已热应用偏移并导出 offsets.json / dumped_offsets.hpp / studio_bones.json"
                                 : "部分导出文件写入失败";
        }
    }

    if (ImGui::Button("平铺转储完整 PE 镜像 -> r5apex_dx12_dump.bin")) {
        if (dumpWorker_.joinable()) dumpWorker_.join();
        dumpBusy_.store(true);
        {
            std::lock_guard<std::mutex> lk(dumpMutex_);
            dumpActionMsg_ = "正在后台导出 234MB 平铺 PE 镜像，请稍候...";
        }
        auto peCopy = ctx.watcher->peInfo();
        auto* memPtr = ctx.mem;
        dumpWorker_ = std::thread([this, memPtr, peCopy]() {
            auto res = dumper::PeDumper::dumpModuleToDisk(*memPtr, peCopy, "r5apex_dx12_dump.bin");
            std::lock_guard<std::mutex> lk(dumpMutex_);
            dumpActionMsg_ = res.message;
            dumpBusy_.store(false);
        });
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
        ImGui::TextWrapped("%s", msgCopy.c_str());
    }

    ImGui::Separator();
    if (hasRep) {
        if (ImGui::BeginTable("##DumpEntries", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY, ImVec2(0, 220))) {
            ImGui::TableSetupColumn("名称");
            ImGui::TableSetupColumn("值");
            ImGui::TableSetupColumn("状态");
            ImGui::TableSetupColumn("来源");
            ImGui::TableHeadersRow();
            for (const auto& e : repView.entries) {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0); ImGui::TextUnformatted(e.name.c_str());
                ImGui::TableSetColumnIndex(1); ImGui::Text("0x%llX", static_cast<unsigned long long>(e.value));
                ImGui::TableSetColumnIndex(2);
                ImGui::TextColored(e.verified ? ImVec4(0.35f, 0.9f, 0.45f, 1.0f) : ImVec4(0.95f, 0.7f, 0.3f, 1.0f),
                                   "%s", e.verified ? "VERIFIED" : "FALLBACK");
                ImGui::TableSetColumnIndex(3); ImGui::TextUnformatted(e.source.c_str());
            }
            ImGui::EndTable();
        }
    } else {
        auto t = game::OffsetStore::instance().snapshot();
        ImGui::Text("当前生效偏移:");
        ImGui::BulletText("LOCAL_PLAYER = 0x%llX", static_cast<unsigned long long>(t.localPlayer));
        ImGui::BulletText("ENTITY_LIST  = 0x%llX", static_cast<unsigned long long>(t.entityList));
        ImGui::BulletText("VIEW_RENDER  = 0x%llX  (VIEW_MATRIX = 0x%llX)",
                          static_cast<unsigned long long>(t.viewRender),
                          static_cast<unsigned long long>(t.viewMatrix));
        ImGui::BulletText("LEVEL_NAME   = 0x%llX", static_cast<unsigned long long>(t.levelName));
    }
}

void MenuUI::drawSystemPage(config::AppConfig& cfg, Context& ctx) {
    ImGui::TextColored(ImVec4(0.45f, 0.78f, 1.0f, 1.0f), "系统选项、热键与配置持久化");
    ImGui::Separator();

    ImGui::Checkbox("包含靶场假人 (npc_dummie)", &cfg.system.includeDummies);
    ImGui::Checkbox("显示同队队友", &cfg.system.includeTeammates);
    ImGui::Checkbox("启用 studiohdr_t 动态跨模型骨骼解析", &cfg.system.useDynamicStudioBones);
    ImGui::Checkbox("启用 ViewMatrix 固定滞后平滑", &cfg.system.useSmoothedMatrix);
    ImGui::SliderInt("覆盖层帧率上限", &cfg.system.overlayFpsLimit, 60, 240);

    ImGui::Separator();
    keySelectorCombo("菜单显示/隐藏热键", cfg.system.menuToggleKey);
    keySelectorCombo("ESP 一键开关热键", cfg.system.espToggleKey);
    keySelectorCombo("安全退出热键", cfg.system.unloadKey);

    ImGui::Separator();
    if (ImGui::Button("保存配置 (config.json)")) {
        config::ConfigManager::instance().saveToFile("config.json");
    }
    ImGui::SameLine();
    if (ImGui::Button("重新加载配置")) {
        config::ConfigManager::instance().loadFromFile("config.json");
        cfg = config::ConfigManager::instance().snapshot();
    }
    ImGui::SameLine();
    if (ImGui::Button("重置默认配置")) {
        cfg = config::AppConfig{};
    }
    ImGui::SameLine();
    if (ImGui::Button("退出 Star-Love")) {
        if (ctx.shouldExit) ctx.shouldExit->store(true);
    }
}

} // namespace star::ui
