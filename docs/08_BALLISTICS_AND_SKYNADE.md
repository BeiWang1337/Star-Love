# 08 - 动态武器弹道预判与高抛雷 (Sky-Nade) 引擎

> 对应源码：[src/game/ballistics.hpp](../src/game/ballistics.hpp)、[src/game/ballistics.cpp](../src/game/ballistics.cpp)、[src/game/entity_scanner.cpp](../src/game/entity_scanner.cpp)、[src/dumper/offset_dumper.cpp](../src/dumper/offset_dumper.cpp)、[src/features/aimbot.cpp](../src/features/aimbot.cpp)、[src/features/esp_renderer.cpp](../src/features/esp_renderer.cpp)

---

## 1. 设计动机：告别硬编码武器 ID 与静态查表误差

早期外部方案（如固定查表武器 ID 与手测离散 `Pitch LUT`）存在三处固有缺陷：
1. 赛季更新后武器索引变动即失效，且无法感知 **Fuse 融丝被动（`fuse_long_throw_passive`）** 或配件对 `CWeaponX` 实例弹速/重力的实时修改；
2. 枪械子弹在 `r5apex_dx12.exe` 中 `projectile_inherit_owner_velocity_scale`（`+0x26B4`）为 **`0.0`**，若强行做 `targetVel - localVel` 反而导致滑铲/横向走位时过补偿偏移；
3. 手测离散俯仰查找表与游戏真实的线性夹限变换存在阶跃和符号约定差异。

Star-Love 直接基于对 `r5apex_dx12.exe` 实机反汇编分析出的内嵌配置结构与发射运动学，实现全自动动态弹道库与闭式精确解算。

---

## 2. 实机逆向校验的核心结构与偏移

通过 `.data` 描述符表、`DataMap` 以及 `.text` 投射物发射路径校验，建立如下运行时读取链：

### 2.1 `CPlayer` 视角、武器句柄与倒地状态
| 字段 | 偏移 | 类型 / 用途 |
|---|---|---|
| `m_latestPrimaryWeapons` | `0x19C4` | `CHandle[2]`，低 16 位为当前激活手持武器/投掷物实体槽位 |
| `m_selectedOffhands` | `0x19D6` | `uint8_t[3]`，副手/能力选槽状态 |
| `camera_origin` | `0x1F78` | `Vec3`，本地玩家真实相机与发射基准原点 |
| `view_angles` | `0x1F84` | `Vec3`，本地相机视角 `(pitch, yaw, roll)`（负 Pitch 为仰视） |
| `m_bleedoutState` | `0x27A8` | `int32_t`，`0` 正常站/蹲，`> 0` 为倒地状态（供 `ignoreKnocked` 过滤） |

### 2.2 `CWeaponX` 内嵌 `WeaponSettings` 实时副本 (`+0x18F8`)
每把 `CWeaponX` 实例在 `+0x18F8` 处携带经过配件/角色被动实时覆写后的完整 `WeaponSettings` 副本。`StarDumper` 通过 `.text` 特征码定位副本基址，并通过 `.data` 中的 `WeaponSettings` 描述符表自动提取以下相对偏移：

| 字段名 | `WeaponSettings` 偏移 | 实地址 (`CWeaponX + 0x18F8 + field`) | 说明 |
|---|---|---|---|
| `menu_icon` | `0x0AB0` | `+0x23A8` | `const char*`，直接识别 `grenade_frag` / `grenade_arc` / `grenade_incendiary` 等武器类别 |
| `projectile_inherit_owner_velocity_scale` | `0x0DBC` | `+0x26B4` | 持有者正面水平速度继承倍率（枪械 `0.00`，投掷物 `1.00`） |
| `projectile_inherit_base_velocity_scale` | `0x0DC0` | `+0x26B8` | 移动载体/平台速度继承倍率 |
| `projectile_launch_speed` | `0x0DC8` | `+0x26C0` | 投射物初速 `units/s`（Frag/Thermite `1300`，Arc Star `2200`，R-301 `29000` 等） |
| `projectile_launch_pitch_offset` | `0x0DCC` | `+0x26C4` | 发射仰角偏置（Frag/Thermite `+9.0°`，Arc Star `+2.0°`，枪械 `0.0°`） |
| `projectile_gravity_scale` | `0x0DD0` | `+0x26C8` | 相对 `sv_gravity` 的重力倍率（Frag/Thermite `1.00`，Arc Star `1.60`） |
| `is_melee_weapon` | `0x0FAA` | `+0x28A2` | `uint8_t` 近战/空手标识 |
| `grenade_view_launch_offset` | `0x1054` | `+0x294C` | `Vec3` 投掷视点起手偏移 |
| `grenade_fuse_time` | `0x1060` | `+0x2958` | 延时引信（Frag `3.50s`，Arc/Thermite `0.00s`） |

全局重力常数从 `*(gameBase + 0x3EE72F8) + 0x58` 实时读出 **`sv_gravity = 750.0f`**，有效重力加速度 $g = 750.0 \times \text{gravity\_scale}$。

---

## 3. 精确俯仰弹道求解 (`BallisticSolver`)

在给定发射原点 $p_0$、目标未来位置 $p_t(t) = p_{\text{target}} + v_{\text{target}} t$、初速 $v_0$ 与重力加速度 $g$ 时，设水平距离 $R = \sqrt{\Delta x^2 + \Delta y^2}$、高度差 $\Delta z = z_t - z_0$。以仰角 $\alpha = -\text{launchPitch}$ 表示，抛体运动满足二次方程：

$$\tan\alpha = \frac{v_0^2 \pm \sqrt{v_0^4 - g(g R^2 + 2 \Delta z v_0^2)}}{g R}$$

- **枪械直瞄低角解 (`solveShot`)**：取 $-$ 根（并在小 $g$ 时使用无消去展开式 $\frac{g(g R^2 + 2 \Delta z v_0^2)}{v_0^2 + \sqrt{\Delta}}$），经 6 次固定点飞行时间迭代收敛后输出 `aimWorldPoint`，同时补偿大仰角斜射与远距重力下坠；
- **ESP 可视化**：开启 `showPredictionPoint` 时，渲染器会在准星最近目标头部旁同步给出实时动态提前点指示标，便于靶场与实战直觉校验。

---

## 4. 高抛雷逆向物理与闭式反演 (`SkynadeSolver`)

通过分析 `r5apex_dx12.exe` 投掷预览与投掷发射路径（`ComputeGrenadeLaunchAngles`、`ComputeGrenadeLaunchVelocity` 与弧线积分器）：

1. **游戏真实视角到发射角映射**：
   $$t = \operatorname{clamp}\left(\frac{\text{viewPitch} + 90^\circ}{90^\circ}, 0, 1\right), \qquad \text{launchPitch} = \text{viewPitch} - t \cdot \text{pitchOffset}$$
   因负 Pitch 为抬头仰角，减去正偏置量相当于自动向上多抬高发射倾角。
2. **闭式解析反函数 (`invertLaunchPitchToViewPitch`)**：
   - 当 $\text{launchPitch} \ge -\text{pitchOffset}$ 时，$\text{viewPitch} = \text{launchPitch} + \text{pitchOffset}$；
   - 当 $\text{launchPitch} < -\text{pitchOffset}$ 时，$\text{viewPitch} = \dfrac{\text{launchPitch} + \text{pitchOffset}}{1 - \text{pitchOffset} / 90^\circ}$。
   结果夹限于 $[-89^\circ, 89^\circ]$ 后回算真实 `launchVel`，无需任何查表插值即可在全仰角区间实现精度 $< 0.01^\circ$ 的闭环还原。
3. **持有者朝向速度继承**：
   按游戏实际逻辑计算自身水平速度在抛射方向上的正向投影 $\max(0, v_{\text{owner},xy} \cdot \hat{f}_{xy}) \cdot \text{inheritOwnerScale}$ 叠加至有效抛射初速。
4. **高抛 (`+` 根) 与引信安全**：
   - **破片手雷 (`Frag`)**：在平地或上坡 $t_{\text{flight}} \le 3.47\text{s} < 3.50\text{s}$，高抛根实现落地即爆 / 过墙头顶空爆；向深崖下方投掷导致高抛超过 $3.5\text{s}$ 引信时，若低抛可达则自动回退低抛并在 HUD 标注引信状态；
   - **铝热剂 (`Thermite`) / 电弧星 (`ArcStar`)**：按菜单 `优先高抛陡角` 开关自由切换“过低矮掩体坠落”或“直投快速粘附”；
   - **混合视角闭环拉枪 (`Aimbot`)**：当高抛目标仰角 $-75^\circ$ 超出当前屏幕顶部视场外时，自动先以 `viewAngles` 角差平稳抬枪，待高抛准星进入屏幕视野后再无缝切回精准 `worldToScreen` 像素锁定。
