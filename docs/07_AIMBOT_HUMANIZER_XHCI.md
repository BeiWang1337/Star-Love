# 07 - 拟人化自瞄、骨骼射线扳机与 xHCI 物理鼠注入

> 对应源码：[src/features/aim_curves.hpp](../src/features/aim_curves.hpp)、[src/features/humanizer.cpp](../src/features/humanizer.cpp)、[src/features/aimbot.cpp](../src/features/aimbot.cpp)、[src/features/triggerbot.cpp](../src/features/triggerbot.cpp)、[src/input/star_mouse.cpp](../src/input/star_mouse.cpp)

---

## 1. 高频自瞄控制流与弹道前向预测 (`Aimbot`)

`aimThread` 以 **~250 Hz（4 ms 周期）** 独立运行，不与 144 Hz UI 渲染争夺线程时间片：
1. 调用 `EntityScanner::refreshViewMatrixFast()` 并向 `MatrixEstimator` 索取最新外推矩阵 `predictedMatrix()`；
2. 过滤存活、队伍、距离 (`maxDistance`)，按配置关节槽位（`JOINT_HEAD` / `JOINT_NECK` / `JOINT_CHEST_UPPER` / `JOINT_PELVIS`）取出精确世界坐标；
3. **弹道飞行时间补偿**：开启 `predictVelocity` 时，按目标距离与武器弹速（默认 `28000 u/s`）估算飞行时间 $t_{\text{flight}} = d / v_{\text{proj}}$，将目标位置前推 `ent.velocity * flightSec`；
4. 计算当前目标与屏幕准星 FOV 夹角（`screenAngleFromCrosshair`），选取 FOV 内最近角距目标进入后续平滑整形管线。

---

## 2. 响应曲线与仿生拟人化管线 (`AimCurves` + `Humanizer`)

为消除传统 PID / 纯线性除以 `smooth` 造成的死锁中心像素和机械锯齿感，位移量 `(dx, dy)` 先经过 [AimCurves](../src/features/aim_curves.hpp) 与 [Humanizer](../src/features/humanizer.cpp) 五级处理：

1. **Perlin 满意度偏置 (`applySatisficingBias`)**：利用缓慢演化的 `perlin1D` 场在瞄准靶心周围注入可控幅度的“人体满意度自然偏置”（接近人类视觉“对准区域即可，不必锁死同一像素”的特征）；
2. **Smootherstep 距离增益 (`computeGain`)**：近准星段自动收敛减阻防止微抖来回震荡，中远距离保持跟枪响应度，并由 `maxStepPx` 限制单步峰值像素突变；
3. **切靶反应延迟渐变 (`Reaction Ramp`)**：切换锁定新目标时触发指数渐变坡道（默认 `95 ms`），避免瞬拉切换；
4. **8~12 Hz 生理微震颤与速度波动**：结合目标距离衰减门控 (`tremorGate`) 叠加高频手抖分量与小比例随机速率扰动；
5. **二阶临界阻尼弹簧 + 亚像素残差累加器**：通过一阶时间常数 `τ = 18 ms` 弹簧滤波平滑加速度，并用 `residualX_` / `residualY_` 保留不足 1 像素的小数步进直到累积过整数阈值后再下发，确保超慢微调拉枪不丢步。

---

## 3. 骨骼线段距离自动扳机 (`Triggerbot`)

[Triggerbot::tick](../src/features/triggerbot.cpp) 不依赖简单的矩形方框碰撞（容易出现擦肩空框误射），而是：
1. 将目标实体的 20 个真实关节投影到屏幕空间；
2. 沿前 17 段躯干/四肢拓扑连线（`kSkeletonLinks[0..16]`）逐一计算**屏幕准星点 `(cx, cy)` 到二维骨骼线段的最短欧氏距离** (`pointToSegmentDist2D`)；
3. 仅当最短距离落入 `hitRadiusPx` 阈值、且持续停留达到 `delayBeforeMs` 并超过开火冷却 `cooldownMs` 时，调用 `StarMouse::clickLeft()` 触发单发点击。

---

## 4. Star-HV xHCI 物理鼠注入 (`StarMouse`)

[StarMouse](../src/input/star_mouse.cpp) 绕过用户态输入钩子与 `SendInput` 标志位检测，直接驱动物理 USB 主机控制器：
1. **`initialize()`**：堆分配 `StarXhciList`，调用 `star_xhci_enumerate()` 与 SDK 辅助函数 `star_mouse_find_best()`，自动识别真正的主物理 USB HID 鼠标并规避带辅助鼠标接口的复合键盘（如接口协议类 `030101`）；实机验证锁定 **`0.1 (VID=373B PID=1155)`**；
2. **`moveRelative()` / `clickLeft()`**：通过 `star_mouse_move(place, generation, ...)` 与 `star_mouse_click(...)` 将合成果断 HID 位移或左键报文字节注入 xHCI Shadow Ring；
3. **设备代次失效自愈 (`reacquireIfStale`)**：当检测到物理 USB 热插拔或休眠恢复导致返回 `STAR_INJECT_STALE_GENERATION` / `STAR_INJECT_UNKNOWN_TARGET` 时自动重新枚举更新 `(place, generation)`，同时支持在无物理鼠或调试环境下按需退化至 `SendInput`。
