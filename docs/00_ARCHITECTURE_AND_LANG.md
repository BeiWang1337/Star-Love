# 00 - 总体架构与语言选型

## 1. 语言选型结论：为什么采用 C++20 (MSVC x64 + MASM)

在项目立项时对比了 **C++20 (MSVC)** 与 **Rust**：

| 维度 | C++20 (MSVC x64 + MASM) | Rust |
|---|---|---|
| 当前构建环境 | VS2022 (`cl 19.44` / `ml64`) + Windows SDK + CMake 原生就绪 | 未安装 `cargo` 工具链 |
| Star-HV ABI v19 亲和度 | 直接包含 `sdk/api.h` 并链接 `sdk/star_vmmcall.asm`，完美支持 `/guard:cf` | 需通过 `cc` / `bindgen` 封装 C 与 MASM，MSVC SEH 无法直接跨 FFI 表达 |
| `#UD` 安全探测 | 原生 `__try / __except` 调用 `star_probe_seh()`，裸机零崩溃 | 需依赖 VEH 全局钩子或额外 C 辅助目标文件 |
| 图形 UI 生态 | `imgui` + `imgui_impl_dx11` + `imgui_impl_win32` 无缝零成本直连 `ID3D11Device` / `dwmapi` | 跨 COM / ImGui 绑定库维护与零拷贝集成成本较高 |

因此工程定型为 **C++20 + CMake (`CMakeLists.txt`) + MSVC `/W4 /utf-8 /guard:cf`**，同时在依赖上仅引入两个单头/精简第三方库：`third_party/imgui` (v1.91.8) 与 `third_party/nlohmann/json.hpp` (v3.11.3)。

---

## 2. 分层架构与线程模型

```
+-----------------------------------------------------------------------+
|                       StarBase.exe (三线程协同)                       |
+-------------------+---------------------------+-----------------------+
|  scanThread (~Hz) |   aimThread (~250 Hz)     |  Main/UI Thread       |
|  EntityScanner    |   Aimbot + Triggerbot     |  OverlayWindow (DX11) |
|  Cr3Resolver      |   MatrixEstimator::pred() |  EspRenderer / Radar  |
|  StudioHdrCache   |   StarMouse (xHCI HID)    |  MenuUI (ImGui 6页签) |
+---------+---------+-------------+-------------+-----------+-----------+
          |                       |                         |
          v                       v                         |
   +-----------------------------------+                    |
   | WorldSnapshotStore (不可变智能指针)|<-------------------+
   +-----------------------------------+
          |
          v
   +-------------------------------------------------------+
   | star_core.lib: MemoryAccessor / Cr3Resolver / HvSession |
   | Star-HV ABI v19 (sdk/star_vmmcall.asm -> VMMCALL)     |
   +-------------------------------------------------------+
```

### 职责边界
1. **底层库 `star_core.lib`**（[CMakeLists.txt](../CMakeLists.txt)）：与 UI 完全解耦，独立服务于 `StarBase.exe` 与命令行工具 `StarDumper.exe`。
2. **`scanThread`**（[src/main.cpp](../src/main.cpp)）：负责进程附着、每 2 秒存活验真、350 ms 周期重建实体名册与骨骼批读，产出不可变的 `std::shared_ptr<const game::WorldSnapshot>`。
3. **`aimThread` (~250 Hz)**：直接通过 `EntityScanner::refreshViewMatrixFast()` 刷取最新视角矩阵喂给 `MatrixEstimator`，并使用外推预测矩阵运行 `Aimbot` 与 `Triggerbot`。
4. **主 UI 线程**：驱动 Win32 消息循环、DWM Alpha 透明合成、ESP 绘制、`RadarRenderer` 以及交互式 `MenuUI`。
