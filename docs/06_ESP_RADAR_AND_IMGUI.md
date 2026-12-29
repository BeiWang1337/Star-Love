# 06 - DirectX 11 + DWM + Dear ImGui 透明覆盖层、UI 动效系统与 ESP 预览

> 对应源码：[src/ui/overlay_window.hpp](../src/ui/overlay_window.hpp)、[src/ui/overlay_window.cpp](../src/ui/overlay_window.cpp)、[src/ui/ui_anim.hpp](../src/ui/ui_anim.hpp)、[src/ui/ui_widgets.hpp](../src/ui/ui_widgets.hpp)、[src/ui/ui_widgets.cpp](../src/ui/ui_widgets.cpp)、[src/ui/theme.hpp](../src/ui/theme.hpp)、[src/ui/menu_ui.hpp](../src/ui/menu_ui.hpp)、[src/features/esp_renderer.cpp](../src/features/esp_renderer.cpp)、[src/features/radar.cpp](../src/features/radar.cpp)

---

## 1. DWM + DirectX 11 透明置顶覆盖层与 DPI / 客户区同步

[OverlayWindow](../src/ui/overlay_window.cpp) 构建独立桌面透明覆盖窗口（不注入游戏 DLL）：
1. **窗口样式**：`WS_POPUP` + `WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE`；
2. **Per-Monitor DPI 与窗口客户区自动对齐**：创建前启用 `SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)`，运行期周期调用 `syncToTargetPid()` 跟踪目标游戏 HWND 客户区左上角与分辨率（窗口/多屏/缩放环境下自动同步 `SetWindowPos` 与交换链缓冲区），避免与系统缩放或标题栏错位；
3. **全窗 Alpha 合成**：调用 `DwmExtendFrameIntoClientArea(hwnd_, &margins)`（`margins = {-1}`），配合交换链透明清屏色 `{0, 0, 0, 0}` 由 DWM 直接合成；
4. **热切换鼠标穿透 (`setClickThrough`)**：菜单收起瞬间立即恢复 `WS_EX_TRANSPARENT` 透传鼠标（即使此时窗口仍在执行 ~110ms 淡出动效也不影响游戏操作）；按下 `[INSERT]` 展开菜单时恢复交互；
5. **帧率门控 (`endFrame`)**：支持自定帧率上限（默认 144 FPS），空余时间精确休眠控制 CPU 占用。

---

## 2. 现代动效 UI 系统与控制面板 (`ui_anim.hpp` / `ui_widgets.cpp` / `MenuUI`)

借鉴多套开源 ImGui 动效框架设计思想，将视觉与交互动效模块化封装在 [ui_anim.hpp](../src/ui/ui_anim.hpp) 与 [ui_widgets.cpp](../src/ui/ui_widgets.cpp)：
1. **帧率无关平滑插值 (`anim::deltaStep` / `smoothFloat` / `smoothColor`)**：采用指数衰减 $1 - e^{-\text{speed}\cdot \Delta t}$ 消除不同刷新率（60/144/240Hz）下的手感差异；
2. **无边框黑曜石 + 曜蓝/青蓝渐变主题 (`Palette`)**：定制顶部品牌栏与实时在线状态胶囊（`HV` / `进程` / `xHCI` 呼吸灯指示点）；
3. **导航栏动效 (`navTab`)**：内置 `ImDrawList` 抗锯齿矢量图标（不依赖第三方图标字体）、选中态文字滑移与左侧垂直指示条跨页平滑滑行 (`indicatorY_`)；
4. **菜单与标签页转场动画**：按 `[INSERT]` 开合窗口平滑淡入淡出；切换导航页触发交叉淡入与 `8 px` 纵向平滑上浮；
5. **自定义控件**：
   - `toggleSwitch`：带说明副标题的全行悬停高亮 + 平滑移动胶囊圆点与光晕；
   - `accentSliderFloat` / `accentSliderInt`：双色渐变填充进度条 + 右上数值胶囊 + 平滑跟手推杆；
   - `espPreviewCard`：ESP 页右侧嵌入**实时战术视觉预览卡片**，所见即所得同步显示四角/完整方框、17 段呼吸姿态骨骼、头圈、血盾条与 `[BOT] T97 21m` 标签；
   - `ToastManager`：保存/重载配置、CR3 刷新与后台 Dumper 操作完成后在屏幕右上角平滑滑入带倒计时进度条的非阻塞通知卡片。

---

## 3. ESP 渲染、视角零滞后直读与配置升级

1. **零滞后矩阵与 `MatrixEstimator` 俯仰门限修复**：[offsets/config](../src/config/app_config.cpp) 引入 `configVersion = 2` 自动升级旧版遗留配置（关闭滞后平滑 `useSmoothedMatrix = false` 与脚趾连线 `includeFootLinks = false`），UI 帧默认每帧无锁直读当帧最新 `ViewMatrix`（`fetchLatestViewMatrix`）；同时修复 [matrix_estimator.cpp](../src/game/matrix_estimator.cpp) 中离群门限 `cNorm` 漏计 `mat[15]` 导致快速抬头/低头误锁锚点的问题；
2. **骨骼极值包络方框**：仅遍历通过 `jointValid[]` 与 `ent + 0xDE0` 计算上限校验的关节投影极值（[esp_renderer.cpp](../src/features/esp_renderer.cpp)），并在 `EspRenderer` 左上角使用深色玻璃战术 HUD 胶囊显示帧率、扫描耗时、当前地图与 ShadowCR3 地址；
3. **分段护盾与血量条**：左侧纵向绘制生命条，右侧根据 `shieldMax`（25/50/75/100/125 白/蓝/紫/金/红）自适应渲染分段护盾值。

---

## 4. 视角对齐 2D 旋转雷达 (`RadarRenderer`)

[RadarRenderer::render](../src/features/radar.cpp) 直接从行主序 `viewMatrix` 第 4 行剪裁系数提取摄像机水平前向向量 `(fx, fy) = (viewMatrix[12], viewMatrix[13])`：
- 结合 Source 引擎右手坐标系正交推导水平右向量 `(rx, ry) = (fy, -fx)`；
- 将世界偏移量 `(dxM, dyM)` 投影到局部雷达前方与右方坐标系，实时绘制可视锥角扇区与敌/友/假人点位，并支持菜单开启时自由拖动定位。
