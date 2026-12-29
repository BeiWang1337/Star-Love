# 02 - 轮换根（Shadow CR3）原理与自适应热切换方案

> 对应源码：[src/core/cr3_resolver.hpp](../src/core/cr3_resolver.hpp)、[src/core/cr3_resolver.cpp](../src/core/cr3_resolver.cpp)、[src/core/memory.cpp](../src/core/memory.cpp)

---

## 1. 什么是 CR3 隔离与“轮换根（Shadow CR3）”

在传统 Windows 环境下，内核 `_KPROCESS.DirectoryTableBase` 字段保存进程的真实 PML4 页表物理基址，大多数外部读写驱动仅读取该静态字段即可完成 `GVA -> GPA` 地址翻译。

现代内核级反作弊（如 EAC 驱动）会通过以下机制使静态 `DirectoryTableBase` 失效：
1. **DTB 与硬件 CR3 剥离**：进程静态 `_KPROCESS.DirectoryTableBase` 指向一份缺少游戏核心私密页映射（甚至刻意清空或诱饵化）的表；而当游戏线程调度到逻辑核执行时，反作弊在上下文切换 / 调度回调中将 CPU 的真实硬件 `CR3` 寄存器切换为一套**私有镜像 PML4（Shadow CR3）**（包含自映射表项、核心私有物理页克隆与校验）；
2. **动态页表轮换（CR3 Rotation）**：每当周期同步或触发保护态切换时，反作弊会重构一套新的 Shadow PML4 物理根并按核刷新，旧根随机失效或失去模块有效映射，导致外挂在运行数秒后突然全量读取失败（全 0 或翻译出错）。

---

## 2. Star-HV 的捕获能力

Star-HV ABI v19 针对这一场景原生提供了静态与动态双通道数据：
1. **`star_ntos_find_by_name` / `star_ntos_find_by_pid`** 返回 `StarNtosFoundProcess`，除 `cr3`（静态 DTB）外，还附带长度为 `STAR_NTOS_ADDRESS_SPACES` (4) 的 `observed_cr3[4]` 数组，记录 Hypervisor 在硬件层观察到的实机载入过的 `CR3`；
2. **`star_ntos_initialize` + `star_ntos_track(maxTracked, &trk)` + `star_ntos_untrack(&trk)`**：按需开启一段极短的硬件 `CR3` 切换拦截窗口（达到捕获进程上限或 5 秒自动超时关闭，窗口外零虚拟化拦截损耗），直接捕抓游戏线程真正压入物理核 `CR3` 寄存器的影子页表根；
3. **`star_ntos_dump`**：全表导出进程与 `address_spaces[4]`，用于极端情况兜底遍历。

---

## 3. `Cr3Resolver` 的三阶段实战解析流程

在 [Cr3Resolver](../src/core/cr3_resolver.cpp) 中，按如下顺序确保任意时刻均锁定可用真根：

### 阶段一：PE 结构真伪验证 (`verifyCr3WithPe`)
仅仅拿到非零 `CR3` 并不足以说明它是有效的游戏页表（诱饵页表往往仍可读取部分公共页或返回全零）。`verifyCr3WithPe(cr3, baseAddress, outImageSize)` 对每个候选根严格校验：
1. 用该 `cr3` 读取 `baseAddress + 0x00`：必须满足 DOS 魔数 `'M' 'Z'`；
2. 读取 `e_lfanew` (`+0x3C`) 并校检范围 `[0x40, 0xF00]`；
3. 读取 `baseAddress + e_lfanew`：必须满足 NT 签名 `"PE\0\0"`；
4. 读取 `OptionalHeader.SizeOfImage` (`+80`)：必须落入合理区间 `[0x1000, 0x80000000]`。

### 阶段二：候选顺序策略 (`selectBestFromProc`)
当目标同时存在静态 `cr3` 与硬件观察根 `observed_cr3[0..3]` 时，按去重优先级排序验证：
1. 先逐个测试 `observed_cr3[1..3]`（多根并发 / Shadow 根通常落在后槽位）；
2. 再测试 `observed_cr3[0]`；
3. 最后回退测试静态 `proc.cr3`。

> 这样即便静态 `DTB` 表面保留了一部分 PE 头但后续加密，只要存在已捕获的更新硬件影子根，也会优先切换至最新硬件根。

### 阶段三：按需短时拦截窗口 (`captureShadowCr3`)
当游戏刚启动或强加密状态下所有已知根均未通过 `verifyCr3WithPe` 时（`resolveByName(..., enableTrackFallback=true)`）：
1. 调用 `star_ntos_initialize(&ntosLayout, &trk)` 初始化进程布局上下文；
2. 调用 `star_ntos_track(16, &trk)` 开启短时拦截，等待 `waitMs`（默认 `250~300 ms`）让目标渲染/逻辑线程完成一次 CPU 调度；
3. 调用 `star_ntos_untrack(&trk)` 立即关闭监控，保持外部零开销；
4. 重新调用 `star_ntos_find_by_pid` + `selectBestFromProc`，若仍未命中则展开 `StarNtosDump::address_spaces[4]` 全槽扫描并更新 `diag_.rotationCount` 与 `diag_.usingShadowCr3`。

### 阶段四：运行期连续失败自愈 (`MemoryAccessor::onReadFailure` -> `revalidateOrRotate`)
在游戏中若遇到反作弊**周期轮换根**：
1. [MemoryAccessor](../src/core/memory.cpp) 统计连续失败计数器 `consecutiveFailures_`；
2. 一旦连续读失败达到阈值 **32 次**，自动触发 `resolver_.revalidateOrRotate()`；
3. 先校验当前 `activeCr3` 是否仍能解出 PE 头（过滤偶发单指针无效）；若确实失效，立即重查 PID 并切至新根或重启 200ms 硬件捕获窗口，实现无感热恢复，UI 的 `CR3 轮换根` 页签会实时显示 `rotationCount`、`trackWindows` 与所有候选根状态。

---

## 4. 实机实测结果记录

在 `r5apex_dx12.exe` 不同运行阶段（保护态 vs 标准态）对 `StarDumper.exe --track` 与 `StarBase.exe` 均完成了实机验证：
- **Shadow CR3 场景 (`PID=7620`)**：
  ```
  [+] Star-HV ABI v19 | PID=7620 | ActiveCR3=0x8119B7000 (ShadowCR3) | Base=0x7FF688580000 | Size=0xDFF3000 | TS=0x6AFE3248
  ```
  成功与静态 DTB 区分并锁定影子根 `0x8119B7000`，随后无报错完成 `.text`/`.rdata`/`.data` 特征扫描与 `234,827,776 bytes` 全镜像导出。
- **标准 DTB 场景 (`PID=14308`)**：
  ```
  [+] Star-HV ABI v19 | PID=14308 | ActiveCR3=0x671C20000 (StaticDTB) | Base=0x7FF688580000 | Size=0xDFF3000 | TS=0x6AFE3248
  ```
  同一套解析路径自动退化兼容普通页表环境。
