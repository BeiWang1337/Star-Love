# 03 - 偏移逆向分析、NetVar 自动投票 Dumper 与 PE 平铺转储

> 对应源码：[src/game/offsets.hpp](../src/game/offsets.hpp)、[src/dumper/pattern_scanner.hpp](../src/dumper/pattern_scanner.hpp)、[src/dumper/offset_dumper.cpp](../src/dumper/offset_dumper.cpp)、[src/dumper/pe_dumper.cpp](../src/dumper/pe_dumper.cpp)、[tools/dumper_cli.cpp](../tools/dumper_cli.cpp)

---

## 1. 目标构建版本与全局指针签名解法

实测目标：`r5apex_dx12.exe` (`TimeDateStamp = 0x6AFE3248`, `SizeOfImage = 0xDFF3000`, `Base = 0x7FF688580000`)。

### 全局核心 RVA（由 `.text` RIP-relative 解码提取）

| 符号 | 实测 RVA | 特征码与解码方式 | 关键逆向发现 |
|---|---|---|---|
| `LOCAL_PLAYER` | `0x3EAE768` | `48 8B 05 ? ? ? ? 48 8D 0D ? ? ? ? 44 88 25` (`dispOff=3, len=7, extra=+8`) | `0x3EAE760` 是 `g_LocalPlayer` 单例基址，真实 `LocalPlayer*` 存放在其 **`+0x08`** (`0x3EAE768`)！若不加 `+8` 将解出无效指针。 |
| `ENTITY_LIST` | `0x6B53758` | `8B 01 83 F8 FF 74 1F 0F B7 C8 48 8D 15 ? ? ? ? 48 C1 E1 05` (`dispOff=13, len=17`) | 步长固定 `0x20` (`shl rcx, 5`)，共 `0x4000` 槽（`524,288 bytes`），全 `.text` 唯一命中。 |
| `VIEW_RENDER` | `0x5269E40` | `44 39 70 5C 74 6C 48 8B 05 ? ? ? ? 48 85 C0 48 8D 48 10` (`dispOff=9, len=13`) | 全局 `CViewRender*` 指针。 |
| `VIEW_MATRIX` | `0x11A390` | `48 8B 82 ? ? ? ? 4C 8B E1 41 8B B8` 直接读 `disp32` (`+3`) | 三跳解算链：`*(*(base + 0x5269E40) + 0x11A390)`，得到 `float[16]` 行主序投影矩阵。 |
| `LEVEL_NAME` | `0x3F02F82` | `48 8B F9 41 B8 00 01 00 00 48 8D 0D ? ? ? ? E8` (`dispOff=12, len=16`) | 靶场输出 `"mp_rr_canyonlands_staging_mu1"`，大厅输出 `"mp_lobby"`。 |

---

## 2. 关键实体字段分布与本版本结构差异

本版二进制相对旧版本存在两处关键结构变化：
1. **`ENT_ORIGIN_PTR = 0x170` 为二级指针**：旧版本实体 `+0x16C` 常直接内嵌 `Vec3`，但本版 `0x16C` 恒为 0，真实坐标必须读取 **`*(uint64_t*)(ent + 0x170)` 再解引用** 得 `Vec3`；
2. **`ENT_BONE_OBJ = 0xDE8` 与 `ENT_CSTUDIOHDR = 0xFD0`**：
   - `*(uint64_t*)(ent + 0xDE8)` 指向骨骼数组指针（每矩阵 `0x30` 字节）；
   - `*(uint64_t*)(ent + 0xFD0) + 0x08` 指向模型不可变 `studiohdr_t*`。

---

## 3. 自动 NetVar Dumper 实战踩坑与投票算法修正

为了避免硬编码易在游戏小更新后全部失效，[OffsetDumper::run](../src/dumper/offset_dumper.cpp) 自动同时读取远程进程的 `.text`、`.rdata` 与 `.data` 末段 16 MiB 进行双向联合提取。最初版本存在两个隐蔽缺陷，实机运行与 PE Dump 剖析后已彻底解决：

### 问题 A：`.data` 尾段基址未按 8 字节对齐导致漏扫
`.data` 节区虚址 `0x334E000`，大小 `0xAB23C6C`，尾部切片起点 `secVa + (vSize - 0x1000000) = 0xCE71C6C` 结尾为 `0xC`（仅 4 字节对齐）。循环以 `k += 8` 步进时始终落在 `...4` / `...C` 上，与 8 字节对齐的 `typedescription_t` 条目（如 `.data+0xD6C2130` 存 `"m_ModelName" -> 0x30`、`.data+0xD6C2BE0` 存 `"m_iTeamNum" -> 0x340`、`.data+0xD6C2718` 存 `"m_vecAbsVelocity" -> 0x160`）完全错位！
- **修复**：向上对齐 `dataTailVa = (dataTailVa + 7) & ~7u`，立即 100% 命中上述全部 `.data` 静态描述符。

### 问题 B：`.text` RecvProp 多类重名碰撞与邻近属性串扰
对于未出现在 `.data` 静态表里的网络属性（如 `m_iHealth`、`m_shieldHealthMax`、`m_lifeState`），若简单取 `.text` 首次命中的 `mov [rip+...], imm32`：
1. `m_iHealth` 在杂项道具/Prop 类初始化器（`.text+0x195FF12`）位于玩家类前面，首次命中错误地返回 `0x1660` 而非玩家/假人基类 `0x330`；
2. `m_iTeamNum` 首次命中的单条 `dword` 指令返回 `0x384`；
3. 向后硬扫 `+0x60` 字节时，紧挨着的上一属性/下一属性指令流（如 `m_shieldHealthMax` 紧跟 `m_shieldHealth = 0x18C`）会互相串扰。

**最终采用的“单属性边界截断 + 成对指令多数投票”算法**（见 `findNetVarOffset`）：
1. 在 `.text` 遍历所有指向 `strRva` 的 `LEA r.., [rip+disp]`；
2. 将扫描终点截断到下一个 `LEA [rip+disp]` 或 `k + 0x60` 二者较小值，彻底杜绝跨属性串扰；
3. 在同一属性初始化块内统计成对出现的 **`mov qword [rip+...], X` (`48 C7 05`) 与 `mov dword [rip+...], X` (`C7 05`)**（这是编译器生成 RecvProp 结构体赋值的典型特征）；
4. 对全 `.text` 所有成对匹配结果投票计数，选得票最高者。实机输出达成 **13/13 VERIFIED**：

```text
[+] Dump 完成: 校验成功 13 项
  LOCAL_PLAYER           = 0x3EAE768    [VERIFIED] .text 特征码 (2 命中)
  ENTITY_LIST            = 0x6B53758    [VERIFIED] .text 特征码 (1 命中)
  VIEW_RENDER            = 0x5269E40    [VERIFIED] .text 特征码 (1 命中)
  LEVEL_NAME             = 0x3F02F82    [VERIFIED] .text 特征码 (1 命中)
  VIEW_MATRIX            = 0x11A390     [VERIFIED] .text CViewRender 指令偏移
  ENT_MODEL_NAME_PTR     = 0x30         [VERIFIED] .data 静态描述符
  ENT_VEC_VELOCITY       = 0x160        [VERIFIED] .data 静态描述符
  ENT_SHIELD_HEALTH      = 0x18C        [VERIFIED] .text 成对初始化器 (1 票)
  ENT_SHIELD_MAX         = 0x190        [VERIFIED] .text 成对初始化器 (1 票)
  ENT_HEALTH             = 0x330        [VERIFIED] .text 成对初始化器 (2 票)
  ENT_TEAM               = 0x340        [VERIFIED] .data 静态描述符
  ENT_SIGNIFIER_PTR      = 0x478        [VERIFIED] .text 成对初始化器 (2 票)
  ENT_LIFESTATE          = 0x698        [VERIFIED] .text 成对初始化器 (1 票)
```

---

## 4. 内存 PE 平铺转储 (`PeDumper`)

[PeDumper::dumpModuleToDisk](../src/dumper/pe_dumper.cpp) 通过 `star_read_gva_exact` 绕过未提交/保护空洞整段读取 `0xDFF3000` 字节镜像（实测耗时 `396.6 ms`，拷贝 `234,827,776 bytes`），随后遍历 NT 节表并将每个节区的：
- `SizeOfRawData` 改写为 `VirtualSize`；
- `PointerToRawData` 改写为 `VirtualAddress`。

这样生成的 `.bin` 转储文件与内存 RVA **1:1 相等**，无需额外重定位修复即可直接拖入 IDA / Ghidra 做静态节区交叉引用与脚本扫描。
