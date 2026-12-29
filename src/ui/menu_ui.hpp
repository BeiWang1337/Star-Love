#pragma once

#include "config/app_config.hpp"
#include "core/cr3_resolver.hpp"
#include "core/hv_session.hpp"
#include "core/memory.hpp"
#include "core/process_watcher.hpp"
#include "dumper/offset_dumper.hpp"
#include "dumper/pe_dumper.hpp"
#include "game/world_snapshot.hpp"
#include "input/star_mouse.hpp"
#include <atomic>
#include <mutex>
#include <string>
#include <thread>

namespace star::ui {

/**
 * @brief 主交互式 ImGui 控制面板
 *
 * 包含 6 个独立功能页：
 *   1. ESP 透视与骨骼
 *   2. 自瞄与拟人化
 *   3. 扳机与 2D 雷达
 *   4. CR3 轮换根诊断与实体监视
 *   5. Offset / PE Dumper
 *   6. 热键与配置管理
 */
class MenuUI {
public:
    MenuUI() = default;
    ~MenuUI();

    struct Context {
        core::HvSession* hv = nullptr;
        core::Cr3Resolver* cr3 = nullptr;
        core::MemoryAccessor* mem = nullptr;
        core::ProcessWatcher* watcher = nullptr;
        input::StarMouse* mouse = nullptr;
        const game::WorldSnapshot* snap = nullptr;
        std::atomic<bool>* shouldExit = nullptr;
    };

    void render(bool menuOpen, Context& ctx);

private:
    void drawEspPage(config::AppConfig& cfg);
    void drawAimPage(config::AppConfig& cfg, Context& ctx);
    void drawTriggerRadarPage(config::AppConfig& cfg);
    void drawCr3Page(Context& ctx);
    void drawDumperPage(Context& ctx);
    void drawSystemPage(config::AppConfig& cfg, Context& ctx);

    int activeTab_ = 0;
    mutable std::mutex dumpMutex_;
    dumper::OffsetDumpReport lastDump_{};
    bool hasDumpReport_ = false;
    std::string dumpActionMsg_;
    std::atomic<bool> dumpBusy_{false};
    std::thread dumpWorker_;
};

} // namespace star::ui
