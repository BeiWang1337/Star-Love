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

## 4. `StudioHdrCache` 按模型指针缓存与 20 关节统一映射 + LOD 异常过滤

[StudioHdrCache](../src/game/studio_hdr.cpp) 彻底消除跨传奇骨骼错位且几乎零性能开销：
1. **统一 20 关节逻辑槽位**：在 [entity_types.hpp](../src/game/entity_types.hpp) 中定义 `kCanonicalBoneNames[20]`（含头部 `def_c_neckB`、颈部 `def_c_neckA`、上/中/下脊柱、骨盆及双臂/双腿/双脚前掌 `def_l_ball` / `def_r_ball`）和 19 段连线拓扑 `kSkeletonLinks[19]`；
2. **首次遇模型仅读一次 12 KiB**：`StudioHdrCache::resolve(mem, shdrAddr)` 在本地按 `shdrAddr` 建立线程安全哈希缓存；首次遇到某个新 `shdr` 指针时，一次性拉取 `0x3000` 字节解析 12 B 骨表 + HitboxSet 兜底，随后整局对战命中相同模型均直接 $O(1)$ 查表返回。

### 5. 实机逆向根因：`ent + 0xDE0` (`maxComputedBone`) 与 `jointValid[]` 防畸变过滤
通过逆向 `r5apex_dx12.exe` 的 `GetBoneOrMatrix`（`.text+0x236E530`）确认：
- `[ent + 0xDE0]`（`uint16_t maxComputedBone`，即 `*(uint16_t*)((ent + 0xDD0) + 0x10)`）保存了引擎该帧 `SetupBones` 实际参与更新的最高骨骼编号；
- 靶场 `npc_dummie`（总 `69` 骨）实测 `[ent + 0xDE0] == 32`（`def_r_ankle = 32`），而 `Revenant`（`177` 骨）实测 `41`；
- 高于 `[ent + 0xDE0]` 的尾部索引（如假人上的 **`def_l_ball = 45`**、**`def_r_ball = 46`** 与手指骨）不会随步态更新（帧间位移恒为 `d = 0.000`），长期停留在旧朝向或横向 `(+29.6, -3.0, +2.6)`（相对脚踝偏出 `42u`），从而在脚底拉出水平穿插三角形并撑大包围盒。

工程上的四层精准防护（[offsets.hpp](../src/game/offsets.hpp)、[studio_hdr.cpp](../src/game/studio_hdr.cpp)、[entity_scanner.cpp](../src/game/entity_scanner.cpp)、[esp_renderer.cpp](../src/features/esp_renderer.cpp)）：
1. **引擎上界硬拦截 (`ent + 0xDE0`)**：批读 `live[i].maxComputedBone`（`entBoneMaxComputed = 0xde0`），只要 `boneIdx > computedLimit` 立即标记 `jointValid[j] = 0`，即便开启 `includeFootLinks` 也不会把未计算的 `45/46` 脚掌骨画出来；
2. **`studiohdr_t` 严格边界裁剪**：`StudioHdrCache` 解析 Hitbox 兜底与回退映射时剔除 `>= numBones` 的越界索引（标记为 `-1`）并限制 `maxBoneIndex < numBones`；
3. **矩阵与解剖学二次校验**：对保留关节计算旋转基模长平方与非零平移校验，并以骨盆 `<= 95u`、`ball -> ankle <= 16u`（且 `dz <= 4u`）及核心骨架段长 `<= 42u` 过滤偶发脏写，写入 `EntityState::jointValid[]`；
4. **`EspRenderer` 与默认配置联动**：`EspConfig::includeFootLinks` 默认关闭（绘制 17 段核心骨骼），计算 2D 包围盒、连线与 Aimbot/Trigger 选择时均严格校验 `jointValid[]`。
