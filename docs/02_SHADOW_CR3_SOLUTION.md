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

### 阶段二：多维评分选优 (`scoreCandidateCr3` / `selectBestFromCandidates`)
实机排查发现 EA Javelin 存在两类高度隐蔽的诱饵与轮换现象：
1. `observed_cr3[0]` 与 `[1]` 在多核调度下会随机互换（即 `staticCr3` 可能出现在 `obs[0]` 或 `obs[1]` 任意槽位），且 `staticCr3` 往往保留了 `"MZ"+"PE"`、甚至可读出 `LOCAL_PLAYER` 与 `ViewMatrix`，但 `*(lp + 0x170)` 不可达（返回全 0）且 `ENTITY_LIST` 全空；
2. 即使此前捕获到的 Shadow CR3 在运行期发生**静默轮换**（如 `0x7FE9BD000 -> 0x7FE44F000`），旧 CR3 也常仍能解出 PE 头并短暂返回冻结的旧坐标页面。

因此放弃“命中 PE 即停止”的线性顺序，改为对 `observed_cr3[0..3]`、`StarNtosDump::address_spaces[4]` 与 `proc.cr3` 全集去重并综合评分：
1. **PE 门控**：未通过 `verifyCr3WithPe` 直接淘汰；
2. **Shadow 加权 (+100)**：只要 `cr3 != staticCr3` 立即大幅领先，杜绝因 `obs[0]/obs[1]` 对调误选 `staticCr3`；
3. **动态页验真 (+10/+10/+20/+40/+15)**：验证 `*(base + LOCAL_PLAYER) -> *(lp + 0x170) -> origin` 是否可读且为有限非零坐标，并抽检 `ENTITY_LIST` 前 64 槽是否存在有效指针；
4. **追踪窗口新根优先 (+10)**：本轮 `captureShadowCr3` 刚捕获且此前未见过的新非静态根优先替换旧 Shadow 根。

### 阶段三：按需短时拦截窗口 (`captureShadowCr3`)
附着时（`resolveByName(..., enableTrackFallback=true)`）无条件开启一次 `150 ms` 短时硬件追踪窗口，不盲信历史残留的 `observed_cr3`：
1. 使用独立 `trackMutex_` 串行化 `star_ntos_initialize(&ntosLayout, &trk)` 与追踪生命周期；
2. 调用 `star_ntos_track(16, &trk)` 开启短时拦截，等待 `waitMs` 后立即 `star_ntos_untrack(&trk)`；
3. 汇集 `star_ntos_find_by_pid` 与 `StarNtosDump::address_spaces[4]` 全部候选进入 `selectBestFromCandidates` 评分选优。

> **为何避免物理页“暴力扫描” CR3 导致闪退？**  
> 直接枚举物理 PFN（`pfn << 12`）反复调 `READ_GVA` 不仅会产生大量命中 MMIO/保留空洞的无意义 VM-Exit 风暴、拖慢目标调度并触发反作弊时序检测，若外部扫描器在栈上分配大结构（如 32KB `StarNtosDump` / 68KB `StarNtosProcessList`）、未提前 `star_touch_writable()` 预提交读缓冲，或在批读超过 `512 items / 4 MiB` 限制后发生页错（`STAR_STATUS_FAULTED`）与多线程竞态，都极易引发程序自身异常或目标环境不稳定。使用 `observed_cr3` + 短时硬件拦截窗口可零暴力探测拿到真实影子根。

### 阶段四：三重运行期轮换自愈（周期巡检 + `LocalPlayer` 原点异常 + 连续失败计数）
仅靠 `PE` 失败被动触发不足以应对“旧根仍可解出 PE 但坐标已冻结”的静默轮换，工程采用三路联动（`revalidateOrRotate`）：
1. **每 2 秒轻量巡检**：[ProcessWatcher::verifyAlive](../src/core/process_watcher.cpp) 每 2 秒触发一次 `35 ms` 硬件追踪窗口排查静默新根；
2. **局内原点自检**：[main.cpp](../src/main.cpp) 的 `scanThread` 若发现 `inGame && local.ptr != 0 && !local.valid`（即 `*(lp + 0x170)` 不可达或读成全零）连续 4 tick，立即强制追踪切根；
3. **32 次失败兜底**：[MemoryAccessor](../src/core/memory.cpp) 连续读失败达 32 次时同样触发热恢复，并在 UI 的 `CR3 轮换根` 页签实时更新 `rotationCount` 与候选列表。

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
