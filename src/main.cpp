#include "config/app_config.hpp"
#include "core/cr3_resolver.hpp"
#include "core/hv_session.hpp"
#include "core/memory.hpp"
#include "core/process_watcher.hpp"
#include "features/aimbot.hpp"
#include "features/esp_renderer.hpp"
#include "features/radar.hpp"
#include "features/triggerbot.hpp"
#include "game/entity_scanner.hpp"
#include "game/matrix_estimator.hpp"
#include "game/offsets.hpp"
#include "game/studio_hdr.hpp"
#include "game/world_snapshot.hpp"
#include "imgui.h"
#include "input/hotkey_manager.hpp"
#include "input/star_mouse.hpp"
#include "ui/menu_ui.hpp"
#include "ui/overlay_window.hpp"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <thread>

int main() {
    SetConsoleOutputCP(CP_UTF8);
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::printf("[*] Star-Love 全功能底座启动中 (Star-HV ABI v%u)...\n",
                star::core::HvSession::abiVersion());

    // 1. 加载配置与偏移热表（不存在时自动落盘默认值）
    auto& cfgMgr = star::config::ConfigManager::instance();
    if (!cfgMgr.loadFromFile("config.json")) {
        cfgMgr.saveToFile("config.json");
    }
    star::game::OffsetStore::instance().loadFromJson("offsets.json");

    // 2. 安全探测 Star-HV（防未加载时 #UD 崩溃）
    star::core::HvSession hv;
    if (!hv.probe()) {
        std::fprintf(stderr, "[-] %s\n", hv.statusSummary().c_str());
        std::fprintf(stderr, "[-] 请先在 Star-HV 虚拟化环境下运行本程序。\n");
        return 1;
    }
    std::printf("[+] Star-HV 在线 (ABI v%u, Selector=0x%08X)\n",
                star::core::HvSession::abiVersion(),
                star::core::HvSession::selector());

    // 3. 初始化核心链路组件
    star::core::Cr3Resolver cr3Resolver;
    star::core::MemoryAccessor memory(cr3Resolver);
    star::core::ProcessWatcher watcher("r5apex_dx12.exe");
    star::game::StudioHdrCache studioCache;
    star::game::MatrixEstimator matrixEst;
    star::game::EntityScanner scanner(memory, studioCache, matrixEst);
    star::game::WorldSnapshotStore snapStore;

    // 4. 枚举 Star-HV xHCI 物理鼠标（失败时仍允许继续运行，可在菜单切回 SendInput）
    star::input::StarMouse starMouse;
    if (starMouse.initialize()) {
        std::printf("[+] %s\n", starMouse.info().lastStatus.c_str());
    } else {
        std::printf("[!] %s（调试期允许回退至 SendInput）\n", starMouse.info().lastStatus.c_str());
    }

    // 5. 初始化透明 DX11 + DWM ImGui 覆盖层
    star::ui::OverlayWindow overlay;
    if (!overlay.create()) {
        std::fprintf(stderr, "[-] 创建 DirectX 11 透明覆盖层失败。\n");
        return 1;
    }
    std::printf("[+] ImGui 覆盖层就绪 (%dx%d)，按 [INSERT] 开关菜单，按 [END] 退出。\n",
                overlay.width(), overlay.height());

    std::atomic<bool> running{true};
    std::atomic<bool> shouldExit{false};

    // 6. 后台采集线程：进程监控 + 轮换根自愈 + 批量实体与骨骼扫描
    std::thread scanThread([&]() {
        auto lastAliveCheck = std::chrono::steady_clock::now();
        auto lastEmergencyRotate = std::chrono::steady_clock::now() - std::chrono::seconds(5);
        int consecutiveBadLocal = 0;
        while (running.load(std::memory_order_relaxed)) {
            auto cfg = cfgMgr.snapshot();
            auto now = std::chrono::steady_clock::now();

            if (!watcher.isAttached()) {
                if (watcher.attach(cr3Resolver, memory)) {
                    auto info = cr3Resolver.info();
                    std::printf("[+] 已附着 r5apex_dx12.exe (PID=%llu, CR3=0x%llX, Base=0x%llX)\n",
                                static_cast<unsigned long long>(info.pid),
                                static_cast<unsigned long long>(info.activeCr3),
                                static_cast<unsigned long long>(info.baseAddress));
                    scanner.reset();
                    consecutiveBadLocal = 0;
                } else {
                    snapStore.publish(std::make_shared<star::game::WorldSnapshot>());
                    std::this_thread::sleep_for(std::chrono::milliseconds(500));
                    continue;
                }
            }

            if ((now - lastAliveCheck) >= std::chrono::seconds(2)) {
                lastAliveCheck = now;
                if (!watcher.verifyAlive(cr3Resolver)) {
                    std::printf("[!] 目标进程已退出或不可达，等待重新启动...\n");
                    watcher.reset();
                    scanner.reset();
                    consecutiveBadLocal = 0;
                    snapStore.publish(std::make_shared<star::game::WorldSnapshot>());
                    continue;
                }
            }

            auto snap = scanner.scanTick(
                watcher.baseAddress(),
                cfg.system.includeDummies,
                cfg.system.includeTeammates,
                cfg.system.useDynamicStudioBones);

            // 若已在局内且存在 LocalPlayer 指针但 Origin 连续不可达/为零，说明命中诱饵静态表或静默轮换旧根，立即强制触发追踪换根
            if (snap->inGame && snap->local.ptr != 0 && !snap->local.valid) {
                ++consecutiveBadLocal;
                if (consecutiveBadLocal >= 4 &&
                    (now - lastEmergencyRotate) >= std::chrono::milliseconds(1500)) {
                    lastEmergencyRotate = now;
                    consecutiveBadLocal = 0;
                    if (cr3Resolver.revalidateOrRotate(true, true, 80)) {
                        scanner.reset();
                        continue;
                    }
                }
            } else {
                consecutiveBadLocal = 0;
            }

            snapStore.publish(std::move(snap));

            std::this_thread::sleep_for(std::chrono::milliseconds(4));
        }
    });

    // 7. 独立高频自瞄与扳机线程（~250Hz，ViewMatrix 直刷 + 预测矩阵）
    std::thread aimThread([&]() {
        star::features::Aimbot aimbot;
        star::features::Triggerbot triggerbot;
        while (running.load(std::memory_order_relaxed)) {
            auto cfg = cfgMgr.snapshot();
            if (watcher.isAttached() &&
                (cfg.aimbot.enabled ||
                 (cfg.aimbot.skynadeEnabled && cfg.aimbot.skynadeAimAssist) ||
                 cfg.trigger.enabled)) {
                scanner.refreshViewMatrixFast(watcher.baseAddress());
                auto snap = snapStore.latest();
                auto predMat = matrixEst.predictedMatrix();
                star::game::Matrix4x4 mat = predMat.value_or(
                    snap ? snap->viewMatrix : star::game::Matrix4x4{});
                aimbot.tick(snap.get(), mat, cfg, starMouse,
                            static_cast<float>(overlay.width()),
                            static_cast<float>(overlay.height()));
                triggerbot.tick(snap.get(), mat, cfg, starMouse,
                                static_cast<float>(overlay.width()),
                                static_cast<float>(overlay.height()));
                std::this_thread::sleep_for(std::chrono::milliseconds(4));
            } else {
                std::this_thread::sleep_for(std::chrono::milliseconds(20));
            }
        }
        starMouse.releaseAll();
    });

    // 8. 主渲染循环：热键响应 + ImGui ESP / 雷达 / 交互菜单
    star::input::HotkeyManager hotkeys;
    star::ui::MenuUI menuUi;
    bool menuOpen = true; // 首次启动默认展开菜单方便配置，按 INSERT 收起
    auto lastWindowSync = std::chrono::steady_clock::now() - std::chrono::seconds(1);

    while (running.load() && !shouldExit.load()) {
        if (!overlay.pumpMessages()) break;

        const auto uiNow = std::chrono::steady_clock::now();
        if (watcher.isAttached() &&
            (uiNow - lastWindowSync) >= std::chrono::milliseconds(250)) {
            lastWindowSync = uiNow;
            overlay.syncToTargetPid(cr3Resolver.info().pid);
        }

        auto cfg = cfgMgr.snapshot();
        if (hotkeys.wasPressed(cfg.system.menuToggleKey)) {
            menuOpen = !menuOpen;
        }
        if (hotkeys.wasPressed(cfg.system.espToggleKey)) {
            cfg.esp.enabled = !cfg.esp.enabled;
            cfgMgr.update(cfg);
        }
        if (hotkeys.wasPressed(cfg.system.unloadKey)) {
            shouldExit.store(true);
            break;
        }

        auto snap = snapStore.latest();
        star::game::Matrix4x4 renderMat{};
        if (cfg.system.useSmoothedMatrix) {
            auto tEval = std::chrono::steady_clock::now() - std::chrono::milliseconds(10);
            renderMat = matrixEst.smoothedMatrix(tEval).value_or(
                snap ? snap->viewMatrix : star::game::Matrix4x4{});
        } else {
            star::game::Matrix4x4 liveMat{};
            if (watcher.isAttached() &&
                scanner.fetchLatestViewMatrix(watcher.baseAddress(), liveMat)) {
                renderMat = liveMat;
            } else {
                renderMat = matrixEst.predictedMatrix().value_or(
                    snap ? snap->viewMatrix : star::game::Matrix4x4{});
            }
        }

        overlay.beginFrame(menuOpen);

        auto cr3Diag = cr3Resolver.diagnostics();
        star::features::EspRenderer::render(
            snap.get(),
            renderMat,
            cfg,
            cr3Diag,
            static_cast<float>(overlay.width()),
            static_cast<float>(overlay.height()),
            ImGui::GetIO().Framerate,
            menuOpen);

        star::features::RadarRenderer::render(snap.get(), renderMat, cfg.radar);

        star::ui::MenuUI::Context uiCtx{};
        uiCtx.hv = &hv;
        uiCtx.cr3 = &cr3Resolver;
        uiCtx.mem = &memory;
        uiCtx.watcher = &watcher;
        uiCtx.mouse = &starMouse;
        uiCtx.snap = snap.get();
        uiCtx.shouldExit = &shouldExit;
        menuUi.render(menuOpen, uiCtx);

        overlay.endFrame(cfg.system.overlayFpsLimit);
    }

    // 9. 优雅退出与资源清理
    running.store(false);
    if (aimThread.joinable()) aimThread.join();
    if (scanThread.joinable()) scanThread.join();
    cfgMgr.saveToFile("config.json");
    overlay.destroy();
    std::printf("[+] Star-Love 已安全退出。\n");
    return 0;
}
