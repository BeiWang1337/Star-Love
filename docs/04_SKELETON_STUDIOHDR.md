# 04 - Packed studiohdr_t 逆向与跨模型动态骨骼系统

> 对应源码：[src/game/entity_types.hpp](../src/game/entity_types.hpp)、[src/game/studio_hdr.hpp](../src/game/studio_hdr.hpp)、[src/game/studio_hdr.cpp](../src/game/studio_hdr.cpp)

---

## 1. 为什么传统硬编码骨骼索引表会在真人传奇上错位？

许多公开资料给出的 Apex 19 骨骼硬编码数组：
```cpp
bones[19] = {11, 9, 7, 6, 5, 4, 14, 16, 18, 21, 23, 25, 27, 28, 29, 45, 30, 31, 32};
```
在靶场训练假人（`dummie_medium_training.rmdl`，共 `69` 根骨骼）上能够对齐身体各关节；但实测将其套用到传奇模型（如 `pilot_heavy_revenant_reborn.rmdl`，实测 `numBones = 177, numHitboxes = 22`）时，右臂与双腿会严重畸变错连——不同体型的传奇在模型前置附属挂件（如斗篷、推进器、机械臂、额外武器骨）数量不同，导致同名标准骨骼在 `BoneMatrix3x4[]` 中的下标整体发生偏移（如 Revenant 的右臂骨与腿骨已不再位于 `21/23/25` 与 `27..32`）。

---

## 2. 骨骼矩阵指针链与世界坐标还原

在 [EntityScanner](../src/game/entity_scanner.cpp) 中，实体世界空间关节位置通过如下两条链路计算：
1. 读取实体原型原点指针：
   `originPtr = *(uint64_t*)(ent + 0x170)` -> `origin = *(Vec3*)originPtr`；
2. 读取骨骼对象数组：
   `boneObj = *(uint64_t*)(ent + 0xDE8)` -> `boneArr = *(uint64_t*)boneObj`；
3. `boneArr` 为 `BoneMatrix3x4` 数组，结构体大小为 **`0x30`（48 字节）**，第 `b` 根骨骼相对实体的局部平移向量位于矩阵第 4 列 (`m[3], m[7], m[11]`)：
   ```cpp
   Vec3 worldJoint = origin + Vec3{ mats[b].m[3], mats[b].m[7], mats[b].m[11] };
   ```

---

## 3. Packed `studiohdr_t` (Respawn v54+) 内存结构解析

每个实体通过 `cstudio = *(uint64_t*)(ent + 0xFD0)` -> `shdr = *(uint64_t*)(cstudio + 0x08)` 指向一块静态共享的 `studiohdr_t` 结构（同模型实体的所有玩家共享同一 `shdr` 地址）。

实测逆向确认 Respawn 紧凑打包格式字段偏移如下：

| 偏移 | 类型 | 字段含义 | 解码公式 |
|---|---|---|---|
| `shdr + 0x34` | `uint16_t` | `hitboxsetindex` | `mstudiohitboxset_t* set = shdr + hbSetOff` |
| `set + 0x02` | `uint16_t` | `numhitboxes` | 碰撞箱数量（Dummy 实测 `24`，Revenant `22`） |
| `set + 0x04` | `int32_t` | `hitboxindex` | 首个 `mstudiobbox_t` 距 `set` 的偏移（典型值 `8`） |
| `hbox` (`0x20` B) | `mstudiobbox_t` | `+0x00 uint16 bone`, `+0x02 uint16 group`, `+0x04 Vec3 bbMin`, `+0x10 Vec3 bbMax` | 关联骨骼编号与包围盒尺寸 |
| `shdr + 0x74` | `uint16_t` | `numbones` | 模型骨骼总数（Dummy `69`，Revenant `177`） |
| `shdr + 0x76` | `uint16_t` | `boneindex` | 首个打包 `mstudiobone_t` 距 `shdr` 的偏移 |
| `bone[b]` (`12` B) | 打包 `mstudiobone_t` | `entryOff = boneIndex + b * 12` | **`nameOff = entryOff + *(uint16_t*)(entryOff + 10)`** |

> 关键点：与传统 Source 引擎 `mstudiobone_t` (216 B) 不同，Apex 新版 `studiohdr_t` 采用 **12 字节紧缩骨表项**，其尾部 `+0x0A` 处存放 `uint16_t sznameindex`，且偏移基准是**当前 `bone[b]` 条目起始位置 `entryOff`**，读取后即为标准 ASCII 骨名（如 `"def_c_neckB"`, `"def_c_spineC"`, `"def_r_ankle"`）。

---

## 4. `StudioHdrCache` 按模型指针缓存与 20 关节统一映射

[StudioHdrCache](../src/game/studio_hdr.cpp) 彻底消除跨传奇骨骼错位且几乎零性能开销：
1. **统一 20 关节逻辑槽位**：在 [entity_types.hpp](../src/game/entity_types.hpp) 中定义 `kCanonicalBoneNames[20]`（含头部 `def_c_neckB`、颈部 `def_c_neckA`、上/中/下脊柱、骨盆及双臂/双腿/双脚前掌 `def_l_ball` / `def_r_ball`）和 19 段连线拓扑 `kSkeletonLinks[19]`；
2. **首次遇模型仅读一次 12 KiB**：`StudioHdrCache::resolve(mem, shdrAddr)` 在本地按 `shdrAddr` 建立线程安全哈希缓存；首次遇到某个新 `shdr` 指针时，一次性拉取 `0x3000` 字节解析 12 B 骨表 + HitboxSet 兜底，随后整局对战命中相同模型均直接 $O(1)$ 查表返回。
