# 01 - Star-HV ABI v19 SDK 接入与安全工程约束

> 对应源码：[sdk/api.h](../sdk/api.h)、[sdk/star_vmmcall.asm](../sdk/star_vmmcall.asm)、[src/core/hv_session.hpp](../src/core/hv_session.hpp)、[src/core/memory.hpp](../src/core/memory.hpp)

---

## 1. 两段式 SEH 安全探测（防裸机 `#UD` 崩溃）

Star-HV 默认 `STAR_HV_SELECTOR = 0x53544152`（ASCII `"STAR"`），通过 `VMMCALL` 指令陷入 Hypervisor。若程序在未加载 Star-HV 的普通 Windows 机器上直接调用 `star_ping_unsafe()`，CPU 会立刻抛出 `#UD (0xC000001D)` 异常导致进程崩溃。

[HvSession::probe()](../src/core/hv_session.cpp) 采用 SDK 提供的 `star_probe_seh()`：
1. **结构化异常处理包裹**：仅由叶函数执行 `VMMCALL`，在 `__try / __except(EXCEPTION_EXECUTE_HANDLER)` 内捕获非 Star-HV 环境下的 `#UD`；
2. **栈金丝雀回读验真**：防止 Hypervisor 未接管但异常被静默吞掉的假阳性；
3. **版本对齐**：使用 `StarVerifyAbi.exe` 检验头文件结构体对齐、枚举与 `STAR_HV_ABI_VERSION == 19`：
   ```
   MSVC SEH probe result: Star-HV active
   ALL ABI CHECKS PASSED (VERSION=19, SELECTOR=0x53544152)
   ```

---

## 2. 控制流防护 (`/guard:cf`) 与外部汇编桩

MSVC 在开启 `/guard:cf`（Control Flow Guard）时禁止某些内联/动态字节码执行方式。项目中已在 [CMakeLists.txt](../CMakeLists.txt) 配置：
- 全局启用 `/guard:cf`；
- 全局定义 `STAR_HV_USE_EXTERNAL_ASM`；
- 通过 `ASM_MASM` 汇编器 (`ml64.exe`) 将 [sdk/star_vmmcall.asm](../sdk/star_vmmcall.asm) 静态编入 `star_core.lib` 与 `StarVerifyAbi.exe`，所有 `VMMCALL` 请求统一经合法链接的符号入口分发。

---

## 3. 大缓冲写触页与堆分配约束

Hypervisor 直接向用户态输出缓冲写入物理翻译数据时，要求目标缓冲页已在操作系统工作集中**提交且具有物理映射**，否则 Hypervisor 写入侧可能触发缺页拒绝（`Write Fault`）。此外 MSVC 线程默认栈较小，大型结构绝不可在栈上直接分配。

项目中的两条硬约束：
1. **大输出结构体一律堆分配**：如 `std::make_unique<StarXhciList>()`（[src/input/star_mouse.cpp](../src/input/star_mouse.cpp)）与 `std::make_unique<StarNtosDump>()`（[src/core/cr3_resolver.cpp](../src/core/cr3_resolver.cpp)）；
2. **所有接收缓冲先调用 `star_touch_writable(ptr, len)`**：在 [entity_scanner.cpp](../src/game/entity_scanner.cpp)、[studio_hdr.cpp](../src/game/studio_hdr.cpp)、[offset_dumper.cpp](../src/dumper/offset_dumper.cpp) 与 [pe_dumper.cpp](../src/dumper/pe_dumper.cpp) 中提交大块 `std::vector<uint8_t>` 前均先触页提交。

---

## 4. 内存访问三件套（`MemoryAccessor`）

[MemoryAccessor](../src/core/memory.hpp) 封装了三类 Hypervisor 原语：
- **`isValidUserPtr(ptr, size)`**：发送请求前过滤空指针、`0x10000` 以下低地址、内核态地址（`> 0x00007FFFFFFFFFFFULL`）及无符号整数溢出；
- **`readExact()` -> `star_read_gva_exact()`**：支持跨页与部分未提交空洞读取大块区域（被 `PeDumper` 与 `PatternScanner` 用于读取 `.text` / `.rdata` 及 234 MB 全镜像）；
- **`readChain()` -> `star_read_gva_chain()`**：单次 VMMCALL 在宿主端完成最多 `STAR_MAX_CHAIN_DEPTH` (16) 跳指针解引用（被 `EntityScanner::readViewMatrix` 用于解析 `*(*(base + VIEW_RENDER) + VIEW_MATRIX)`）；
- **`readBatch()` -> `star_read_gva_batch()`**：自动严格遵守 ABI 上限 **`STAR_MAX_BATCH_ITEMS = 512`** 与 **`STAR_MAX_BATCH_BYTES = 4 MiB`** 分片切块。
