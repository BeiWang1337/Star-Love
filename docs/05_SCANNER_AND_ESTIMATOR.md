# 05 - 批读实体扫描管线与 ViewMatrix 时序滤波器

> 对应源码：[src/game/entity_scanner.hpp](../src/game/entity_scanner.hpp)、[src/game/entity_scanner.cpp](../src/game/entity_scanner.cpp)、[src/game/matrix_estimator.hpp](../src/game/matrix_estimator.hpp)、[src/game/matrix_estimator.cpp](../src/game/matrix_estimator.cpp)、[src/game/world_snapshot.hpp](../src/game/world_snapshot.hpp)

---

## 1. 两阶段名册机制 + 三轮分散聚集批读（Scatter-Gather Batch）

`ENTITY_LIST`（`0x6B53758`）总容量为 `0x4000` (16,384) 个槽位，每槽位步长 `0x20`，直接每帧扫描全表既浪费带宽也无必要。项目将扫描划分为低频**名册重建**与高频**实时刷新**：

### A. 名册重建 (`EntityScanner::rebuildRoster`，每 350 ms 触发)
1. 整块读取 `0x4000 * 0x20 = 524,288 bytes` 实体列表，过滤无效用户指针，得到非空槽位（典型对局约数十至百余个有效实体）；
2. **Batch 第 1 轮**：用单次 `readBatch` 并发拉取所有非空候选实体的 `vtable`、`modelPtr`、`originPtr`、`health`、`team`、`lifeState`、`boneObj`、`cstudio`；
3. 按 `health ∈ (0, 1000]`、`team ∈ (0, 200]`、`vtable == localVt`（或 `includeDummies` 开启时的 `npc_dummie`）预筛后，发起 **Batch 第 2 轮** 解析 `signifier`、`modelName` 与 `*(cstudio + 0x08) -> studiohdr_t*`，写入活跃名册 `roster_`。

### B. 高频实时刷新 (`EntityScanner::scanTick`)
1. 检查 `LEVEL_NAME`（排除 `mp_lobby` / `nomap`）与 `LOCAL_PLAYER`，若切换地图自动清空名册及视角矩阵指针缓存；
2. 更新名册内所有存活实体的 `health / shield / team / velocity / *originPtr / *boneObj`；
3. 调用 `StudioHdrCache::resolve` 为各实体查明 `maxBoneIndex`，将所有目标的连续 `BoneMatrix3x4[]` 切片地址合并到同一批读请求 **`bonePool`**（由 `MemoryAccessor::readBatch` 按每批最多 512 项 / 4 MiB 自动切分发送给 Star-HV），一次性取回全部目标的全套骨骼。

---

## 2. ViewMatrix 3 跳链缓存与时序滤波器 (`MatrixEstimator`)

跨进程读取外部 Overlay 与主游戏渲染存在固有的时钟相位差：当玩家快速甩鼠旋转视角时，若 ESP 与自瞄直接使用过时的离散帧矩阵，骨骼框和目标点会在屏幕上产生视觉拖影或周期抖动。

### 快速矩阵直读缓存 (`readViewMatrix`)
- 首次解析使用 `mem_.readChain(gameBase, {VIEW_RENDER, VIEW_MATRIX}, 2, &matPtr, 8)` 仅需 **1 次 VMMCALL** 完成三级解引用；
- 解析成功后缓存 `cachedMatrixPtr_`，后续高刷采集及 `aimThread`（`refreshViewMatrixFast()`）每次仅需 **1 次 64 字节直读**。

### 时序滤波器双出口 (`MatrixEstimator`)
[MatrixEstimator](../src/game/matrix_estimator.hpp) 内部维护长度 `kHistCap = 32` 的环形历史队列与低通滤波速度 `vel_[16]`：
1. **物理离群门（Outlier Gate）**：利用上帧旋转变化上限 `kOmegaMax = 30.0 rad/s`（裕度 `kRotMargin = 1.5`）与位移变化上限 `kTransMargin = 4000.0` 拦截过场切换、死亡观战瞬跳帧带来的非法脏矩阵；
2. **前向预测模式 `predictedMatrix()`**（面向 `aimThread` 与 `Triggerbot`）：依据当前视角变化速度向外推进 `kPresentLead = 3 ms`（最大截断 `kMaxExtrap = 24 ms`），抵消跨进程读取到实际 xHCI 注入之间的延迟；
3. **固定滞后高斯平滑 `smoothedMatrix(now - 10ms)`**（面向 `EspRenderer`）：以评估时刻 `now - 10ms` 为中心，对 `±60ms` 窗口样本按高斯核 $\sigma = 12\text{ ms}$ 加权平均，使高速转身时的屏幕骨骼绘制流畅顺滑。
