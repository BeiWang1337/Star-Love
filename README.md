# Star-Love (Star-HV ABI v19 Base)

基于 **Star-HV (ABI v19)** 硬件辅助虚拟化接口构建的模块化 C++20 外部底座与自动化分析套件，面向本地隔离调试环境与驱动/内核观测研究，涵盖 **轮换根（Shadow CR3）自适应解析**、**全自动签名与 NetVar Dumper**、**PE 内存平铺转储**、**Packed `studiohdr_t` 动态骨骼解析**、**DirectX 11 + DWM + Dear ImGui 透明覆盖层** 以及 **xHCI 物理层鼠标注入**。

---

## 目录与模块划分

代码与教程严格遵循**单一职责 / 一模块一文件一文档**原则：

| 目录 / 文件 | 核心模块 | 说明 |
|---|---|---|
| `sdk/` | Star-HV SDK (`ABI v19`) | `api.h`、`star_vmmcall.asm`（支持 `/guard:cf` CFG）、`verify_abi.c` |
| `src/core/` | 虚拟化通信核心 | `HvSession`（SEH 探测）、`Cr3Resolver`（Shadow CR3 解析/热切换）、`MemoryAccessor`（512 项批读/指针链）、`ProcessWatcher`（PE 解析/存活检测） |
| `src/game/` | 游戏模型与时序状态 | `OffsetStore`（JSON 热加载偏移表）、`BallisticSolver` / `SkynadeSolver`（动态弹道与高抛雷解算）、`StudioHdrCache`（动态骨骼/Hitbox 解析）、`MatrixEstimator`（外推与高斯平滑）、`EntityScanner`、`WorldSnapshot` |
| `src/dumper/` | 自动化逆向工具链 | `PatternScanner`（特征码与 RIP 解码）、`OffsetDumper`（`.text` + `.data` + `.rdata` 投票提取）、`PeDumper`（PE 平铺转储） |
| `src/input/` | 物理层输入与热键 | `StarMouse`（xHCI Shadow Ring HID 注入与代次自愈）、`HotkeyManager` |
| `src/features/` | 功能层 | `EspRenderer`、2D `RadarRenderer`、`AimCurves`、`Humanizer`、`Aimbot`、`Triggerbot` |
| `src/ui/` | 图形界面与覆盖层 | `OverlayWindow`（DX11 + DWM 透明窗体与鼠标穿透切换）、`MenuUI`（6 页签面板）、`theme`（深色主题与微软雅黑中文字体） |
| `src/config/` | 配置管理 | `ConfigManager`（`nlohmann/json` 持久化 `config.json`） |
| `tools/` | 独立命令行工具 | `dumper_cli.cpp` -> `StarDumper.exe` |
| `docs/` | 分功能原理教程 | 9 篇独立 `.md` 文档，逐模块记录逆向过程与实现细节 |

---

## 编译语言与工具链说明

- **实现语言**：**C++20 (MSVC x64 + MASM `ml64`)**
- **选型原因**：
  1. 当前工作环境未安装 Rust (`cargo`)，具备完整的 VS2022 MSVC + Windows SDK (DX11/DWM) + CMake + MASM 工具链；
  2. Star-HV 官方 SDK 原生提供 C11/C++ 头文件与 MSVC `/guard:cf` 兼容外部汇编桩 (`star_vmmcall.asm`)，可直接启用 MSVC `__try/__except`（`star_probe_seh()`）捕获裸机 `#UD`，无需维护额外的 FFI/CABI 桥接层；
  3. DirectX 11 + DWM + Dear ImGui 在 C++ 下零封装损耗，可与高频采集/自瞄线程直接共享无锁/不可变快照。

详细架构分析见 [docs/00_ARCHITECTURE_AND_LANG.md](docs/00_ARCHITECTURE_AND_LANG.md)。

---

## 构建与运行

在仓库根目录执行一键构建脚本（需安装 Visual Studio 2022 C++ 桌面开发套件与 CMake）：

```bat
build.bat
```

构建产物统一输出至 `build\bin\`：

1. **ABI 与虚拟化环境自检**
   ```bat
   build\bin\StarVerifyAbi.exe
   ```
   正常输出：`MSVC SEH probe result: Star-HV active` 及 `ALL ABI CHECKS PASSED (VERSION=19, SELECTOR=0x53544152)`。

2. **独立偏移 / 骨骼 / PE 转储器**
   ```bat
   build\bin\StarDumper.exe                    # 导出 offsets.json / dumped_offsets.hpp / studio_bones.json
   build\bin\StarDumper.exe --track            # 强制开启硬件 CR3 追踪窗口捕获轮换根
   build\bin\StarDumper.exe --pe-dump dump.bin # 同时导出节区平铺对齐的 PE 镜像
   ```

3. **完整覆盖层主程序**
   ```bat
   build\bin\StarBase.exe
   ```
   - `[INSERT]`：展开 / 收起 ImGui 控制面板（自动切换 `WS_EX_TRANSPARENT` 鼠标穿透）
   - `[F1]`：一键开关 ESP 透视
   - `[END]`：安全停止线程、保存 `config.json` 并卸载

---

## 分模块原理教程索引

1. [00 - 总体架构与语言选型](docs/00_ARCHITECTURE_AND_LANG.md)
2. [01 - Star-HV ABI v19 SDK 接入与安全工程约束](docs/01_STAR_HV_SDK.md)
3. [02 - 轮换根 (Shadow CR3) 原理与自适应热切换方案](docs/02_SHADOW_CR3_SOLUTION.md)
4. [03 - 偏移逆向分析、NetVar 自动投票 Dumper 与 PE 平铺转储](docs/03_OFFSET_REVERSING_DUMPER.md)
5. [04 - Packed studiohdr_t 逆向与跨模型动态骨骼系统](docs/04_SKELETON_STUDIOHDR.md)
6. [05 - 批读实体扫描管线与 ViewMatrix 时序滤波器](docs/05_SCANNER_AND_ESTIMATOR.md)
7. [06 - DirectX 11 + DWM + Dear ImGui 透明覆盖层、ESP 与 2D 雷达](docs/06_ESP_RADAR_AND_IMGUI.md)
8. [07 - 拟人化自瞄、骨骼射线扳机与 xHCI 物理鼠注入](docs/07_AIMBOT_HUMANIZER_XHCI.md)
9. [08 - 动态武器弹道预判与高抛雷 (Sky-Nade) 引擎](docs/08_BALLISTICS_AND_SKYNADE.md)
