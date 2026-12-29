# 06 - DirectX 11 + DWM + Dear ImGui 透明覆盖层、ESP 与 2D 雷达

> 对应源码：[src/ui/overlay_window.hpp](../src/ui/overlay_window.hpp)、[src/ui/overlay_window.cpp](../src/ui/overlay_window.cpp)、[src/ui/theme.hpp](../src/ui/theme.hpp)、[src/ui/menu_ui.hpp](../src/ui/menu_ui.hpp)、[src/features/esp_renderer.cpp](../src/features/esp_renderer.cpp)、[src/features/radar.cpp](../src/features/radar.cpp)

---

## 1. DWM + DirectX 11 透明置顶覆盖层机制

[OverlayWindow](../src/ui/overlay_window.cpp) 构建独立的全屏桌面透明覆盖窗口（不注入游戏 DLL）：
1. **窗口样式**：`WS_POPUP` + `WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE`；
2. **全窗 Alpha 合成**：调用 `DwmExtendFrameIntoClientArea(hwnd_, &margins)`（`margins = {-1}`），配合交换链透明背景清屏色 `{0, 0, 0, 0}`，由 DWM 直接合成在游戏画面之上；
3. **热切换鼠标穿透 (`setClickThrough`)**：
   - 菜单收起时（`menuOpen == false`）：自动添加 `WS_EX_TRANSPARENT`，所有鼠标移动与点击 100% 透传给游戏窗口；
   - 按下 `[INSERT]` 展开菜单时：动态移除 `WS_EX_TRANSPARENT` 并调用 `SetForegroundWindow`，允许正常点击滑块、下拉框、颜色选择器与拖拽 2D 雷达窗体；
4. **帧率门控 (`endFrame`)**：支持自定帧率上限（默认 144 FPS），空余时间通过精确休眠控制 CPU 占用。

---

## 2. 中文界面与交互式控制面板 (`MenuUI`)

- [theme.hpp / theme.cpp](../src/ui/theme.hpp)：开机加载 Windows 系统微软雅黑（`C:\Windows\Fonts\msyh.ttc`）完整简体中文字符集（`GetGlyphRangesChineseSimplifiedCommon`）及深灰蓝现代配色方案；
- [MenuUI](../src/ui/menu_ui.hpp) 分为 6 个独立导航页：
  1. **ESP 与骨骼**：透视总开关、距离、方框类型（四角/完整）、19 段骨骼及脚部连线、头圈、血条/护盾条、模型名、准星射线、自定义 RGBA 调色盘；
  2. **自瞄与拟人化**：自瞄按键、FOV 圆、平滑度、单步像素上限、目标部位（头/颈/胸/骨盆）、弹道预测速度，以及拟人化反应延迟、手抖振幅/频率与 Perlin 游走参数；
  3. **扳机与雷达**：骨骼射线扳机按键/像素半径/前摇/冷却配置，以及 2D 雷达位置/半径/探测距离开关；
  4. **CR3 轮换根**：实时显示 `StaticDTB`、`ActiveCR3`、`observed_cr3[0..3]`、切根次数 `rotationCount`、拦截窗口计数与手动触发硬件捕获/重校按钮；
  5. **Dumper 工具**：直接在界面内通过后台线程异步扫描偏移、保存 `offsets.json` / `dumped_offsets.hpp` / `studio_bones.json` 或导出平铺 PE 镜像（不阻塞主渲染循环，并使用加锁按值拷贝的 `ModulePeInfo`），并内置滚动表格预览验证结果；
  6. **系统与配置**：开关靶场 `npc_dummie`、开关动态 `studiohdr_t`、切换平滑/预测矩阵（默认关闭固定 10ms 滞后以紧跟视角移动）、热键绑定、`config.json` 读写与安全退出按钮。

---

## 3. ESP 渲染与骨骼自适应包络算法 (`EspRenderer`)

1. **骨骼极值包络方框**：若实体拥有有效 `hasSkeleton`（[esp_renderer.cpp](../src/features/esp_renderer.cpp)），仅遍历通过 `jointValid[]` 校验的关节屏幕坐标取 `[minX, maxX] × [minY, maxY]`（并在默认未启用 `includeFootLinks` 时排除脚趾骨）再外扩边距；相对死板的固定高度估算，**可完美贴合玩家站立、蹲伏、滑铲与跳跃姿态**；
2. **分段护盾与血量条**：左侧纵向绘制生命条，右侧根据 `shieldMax`（25/50/75/100/125 白/蓝/紫/金/红）自适应渲染分段护盾值。

---

## 4. 视角对齐 2D 旋转雷达 (`RadarRenderer`)

[RadarRenderer::render](../src/features/radar.cpp) 直接从行主序 `viewMatrix` 第 4 行剪裁系数提取摄像机水平前向向量 `(fx, fy) = (viewMatrix[12], viewMatrix[13])`：
- 结合 Source 引擎右手坐标系正交推导水平右向量 `(rx, ry) = (fy, -fx)`；
- 将世界偏移量 `(dxM, dyM)` 投影到局部雷达前方与右方坐标系，实时绘制可视锥角扇区与敌/友/假人点位，并支持菜单开启时自由拖动定位。
