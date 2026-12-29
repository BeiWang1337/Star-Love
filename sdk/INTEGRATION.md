# Star-HV SDK 接入指南 (`ABI v19`)

> **适用版本**：`hypercall::VERSION = 19` · **默认 Selector**：`"STAR"` (`0x53544152`) · **架构**：`x86_64` (AMD SVM)
> **交付头文件**：[`sdk/api.h`](api.h)（纯 C11 / C++17 单头文件，零外部依赖） · **可选汇编桩**：[`sdk/star_vmmcall.asm`](star_vmmcall.asm)

---

## 目录

1. [架构总览与设计原则](#1-架构总览与设计原则)
2. [快速接入（C / C++ 与 Rust）](#2-快速接入c--c-与-rust)
3. [安全存在性探测（防 `#UD` 崩溃）](#3-安全存在性探测防-ud-崩溃)
4. [底层 `VMMCALL` 协议、命令码与状态码](#4-底层-vmmcall-协议命令码与状态码)
5. [核心功能接入详解](#5-核心功能接入详解)
   - [5.1 USB / xHCI 隐蔽鼠标注入 (`mouse`)](#51-usb--xhci-隐蔽鼠标注入-mouse)
   - [5.2 Windows 进程查找与 CR3 解析 (`ntos`)](#52-windows-进程查找与-cr3-解析-ntos)
   - [5.3 高性能物理/虚拟内存读写、批量读取与指针链 (`memory`)](#53-高性能物理虚拟内存读写批量读取与指针链-memory)
   - [5.4 系统运行态、vTPM、APIC 与嵌套虚拟化诊断](#54-系统运行态vtpmapic-与嵌套虚拟化诊断)
6. [编译特性与权限门禁对照表](#6-编译特性与权限门禁对照表)
7. [端到端实战示例（C++17）](#7-端到端实战示例c17)
8. [常见接入陷阱与排查清单](#8-常见接入陷阱与排查清单)

---

## 1. 架构总览与设计原则

Star-HV 是一款 Type-1 裸金属虚拟化监视器，具备以下与上层程序接入密切相关的特性：

- **无驱动直连（Zero-Driver Ring-3 / Ring-0）**  
  `VMMCALL` 指令在硬件与 Star-HV 截获路径上没有任何特权级限制（CPL=3 普通进程与 CPL=0 内核驱动调用行为完全等价）。外部程序无需加载内核驱动或打开设备句柄，直接包含 [`sdk/api.h`](api.h) 即可与 Hypervisor 通信。
- **零感知隐藏（Stealth First）**  
  Star-HV 刻意抹除所有 `CPUID` Hypervisor 标志位（`0x1.ECX[31] = 0`，`0x4000_0000+` 清零）。**不能**通过 `CPUID` 检测 Star-HV 是否存在；所有未知来源或无 Selector 匹配的 `VMMCALL` 都会按原生硬件行为抛出 `#UD`（非法指令异常），因此未确认环境前必须使用安全探测。
- **契约化 ABI（Selector + Version + Magic）**  
  每次调用都在 `RAX[63:32]` 携带 4 字节 Selector、在 `RAX[31:16]` 携带 ABI 版本号 `19`。任何结构体写入输出缓冲前都会做完整越界与页权限校验；**头部字段（`magic` / `version` / `bytes`）总是在所有数据写入完毕后最后写入**，失败的调用不会部分污染或暴露未校验结构。
- **纯内存读写快速路径（Untimed Fast Path）**  
  `READ_*`、`WRITE_*`、`TRANSLATE_GVA`、`READ_GVA_BATCH`、`READ_GVA_CHAIN` 在核心路径上不触碰全局计数器或串口追踪锁，直接通过直通物理映射在单一读锁 NPT 会话中完成 RAM-to-RAM 拷贝，兼顾极高吞吐与极低延迟。

---

## 2. 快速接入（C / C++ 与 Rust）

### 2.1 C / C++ 项目接入（推荐直接引入 `sdk/api.h`）

将 [`sdk/api.h`](api.h) 复制到您的项目 `include/` 目录即可，**纯标准库依赖**（`<stdint.h>`、`<stddef.h>`、`<stdbool.h>`、`<string.h>`）。

#### 工具链编译说明

| 工具链 | 默认命令 | 说明 |
|---|---|---|
| **Clang / MinGW-GCC (C11)** | `clang -std=c11 -O2 app.c -o app.exe` | 使用内置 GNU C 内联汇编 |
| **Clang++ / G++ (C++17+)** | `clang++ -std=c++17 -O2 app.cpp -o app.exe` | 完整 `extern "C"` 与 `alignas(8)` 兼容 |
| **MSVC 纯头文件模式（默认）** | `cl /W4 /O2 app.cpp` | 自动在只读可执行 `.text` 节生成 48 字节 Win64 Stub 与 15 字节探测 Stub，开箱即用 |
| **MSVC 开启 `/guard:cf` (CFG) 或 CET** | `ml64 /c star_vmmcall.asm`<br>`cl /W4 /O2 /guard:cf /DSTAR_HV_USE_EXTERNAL_ASM app.cpp star_vmmcall.obj` | **重要**：开启控制流防护（Control Flow Guard）时必须定义 `STAR_HV_USE_EXTERNAL_ASM` 并链接 [`sdk/star_vmmcall.asm`](star_vmmcall.asm)，避免间接调用纯字节数组触发 CFG 异常（`0xC0000409`） |

#### 自定义私有 Selector

如果您的 Star-HV 固件镜像是通过环境变量 `STAR_HYPERCALL_SELECTOR` 编译的（例如 `STAR_HYPERCALL_SELECTOR=X9K2`），只需在 `#include "api.h"` 之前覆盖 `STAR_HV_SELECTOR`：

```c
#define STAR_HV_SELECTOR STAR_HV_SELECTOR_4CC('X', '9', 'K', '2')
#include "api.h"
```

#### ⚠️ 栈安全提醒（Heap vs Stack）

以下 Dump / 传输结构体积较大，**严禁直接声明在普通线程栈上**，请使用 `calloc` / `malloc` / `std::unique_ptr` 或静态全局变量：

| 结构体 | 大小 | 推荐分配方式 |
|---|---|---|
| `StarNtosProcessList` | **69,696 B** (~68.1 KiB) | 堆分配（`calloc` / `make_unique`） |
| `StarNtosDump` | **32,960 B** (~32.2 KiB) | 堆分配（`calloc` / `make_unique`） |
| `StarXhciList` | **23,360 B** (~22.8 KiB) | 堆分配 |
| `StarInjectBlock` | **20,488 B** (~20.0 KiB) | 堆分配（单次 1~2 事件请改用栈安全的 `star_mouse_*` 或 88B `StarInjectBlockSmall`） |
| `StarXhciDump` | **11,192 B** (~10.9 KiB) | 堆分配 |
| `StarApicDump` | **9,048 B** (~8.8 KiB) | 堆分配 |
| `StarMachineDump` / `StarNestedDump` | **2,432 B** / **1,912 B** | 堆或谨慎栈分配 |
| `StarVtpmDump` / `StarInjectResult` / `StarGvaWalk` / `StarNtosFoundProcess` | **536 B** / **560 B** / **248 B** / **216 B** | 栈安全 |

---

### 2.2 Rust 项目接入

同仓或同生态 Rust 工具可直接引入 `crates/hypercall`（`no_std` 零额外依赖）：

```toml
[dependencies]
hypercall = { path = "../Star-HV/crates/hypercall" }
```

参考现成工具源码：
- 鼠标枚举与脚本回放：[`tools/mouse/src/main.rs`](../tools/mouse/src/main.rs) & [`tools/mouse/src/lib.rs`](../tools/mouse/src/lib.rs)
- 进程解析、批读与指针链：[`tools/hv-read/src/main.rs`](../tools/hv-read/src/main.rs)
- PDB 符号解析与 CR3 追踪：[`tools/ntos/src/main.rs`](../tools/ntos/src/main.rs)
- 内存基准与 `GvaPageReader`：[`tools/mem-bench/src/main.rs`](../tools/mem-bench/src/main.rs)

---

## 3. 安全存在性探测（防 `#UD` 崩溃）

由于 `CPUID` 不暴露虚拟化存在标志，在未安装或未引导进入 Star-HV 的机器上直接执行 `VMMCALL` 会触发 `#UD`（`0xC000001D EXCEPTION_ILLEGAL_INSTRUCTION` / Linux `SIGILL`）。

### Windows (MSVC / Clang-cl) — 直接调用 `star_probe_seh()`

`sdk/api.h` 已内置二段式零崩溃探测器 `star_probe_seh()`：
1. **第一段（Leaf SEH Probe）**：在完全不改写栈指针与任何非易失性寄存器的 15 字节叶函数存根（外部汇编模式下为带完整 `.pdata` 展开信息的 `star_vmmcall_asm`）内发起零长度 `STAR_CMD_READ_GPA(Own)`，安全捕获 `#UD`（`0xC000001D`）并返回 `false`；
2. **第二段（Canary 自读验真）**：若未抛 `#UD` 且返回 `STAR_STATUS_OK`，再通过 `STAR_CMD_READ_GVA` 读取自身栈上的 64 位魔数金丝雀值并比对，**彻底杜绝其它第三方 Hypervisor（VMware/KVM/Hyper-V）返回伪造状态导致误判**。

```c
#include "api.h"
#include <stdio.h>

int main(void) {
    if (!star_probe_seh()) {
        printf("Star-HV is NOT active (or selector/version mismatch).\n");
        return 1;
    }
    printf("Star-HV ABI v%u connected.\n", STAR_HV_ABI_VERSION);
    return 0;
}
```

### Linux (GCC / Clang) — 使用 `SIGILL` + `sigsetjmp` 探测

```c
#include "api.h"
#include <setjmp.h>
#include <signal.h>

static sigjmp_buf g_sigill_jmp;
static void on_sigill(int sig) { (void)sig; siglongjmp(g_sigill_jmp, 1); }

bool star_probe_posix(void) {
    struct sigaction sa = {0}, old_sa = {0};
    sa.sa_handler = on_sigill;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGILL, &sa, &old_sa);
    bool ok = false;
    if (sigsetjmp(g_sigill_jmp, 1) == 0) {
        ok = star_ping_unsafe();
    }
    sigaction(SIGILL, &old_sa, NULL);
    return ok;
}
```

---

## 4. 底层 `VMMCALL` 协议、命令码与状态码

### 4.1 寄存器传递约定

Star-HV 故意不使用 `RBX`（Rust 内联汇编保留寄存器），全部参数与返回仅涉及以下寄存器：

| 寄存器 | 缓冲区型命令（Dump / xHCI / NTOS） | 纯寄存器内存命令（`READ_*` / `WRITE_*` / `TRANSLATE` / `BATCH` / `CHAIN`） |
|---|---|---|
| **`RAX` (In)** | `(SELECTOR << 32) \| (VERSION << 16) \| code` | 同左 |
| **`RAX` (Out)** | `StarStatus`（`0` = `Ok`） | `StarStatus`（`0` = `Ok`） |
| **`RDI` (In)** | 输出缓冲区线性地址（**必须 8 字节对齐**） | 目标地址 / `BatchReadItem[]` 地址 / `ChainReadSpec*` 地址 |
| **`RSI` (In)** | 输出缓冲区容量字节数 | 调用方缓冲区线性地址（`TRANSLATE` 和 `BATCH` 须为 `0`） |
| **`RDX` (In)** | 输入结构线性地址（无输入则须为 `0`，有输入需 8B 对齐） | 传输字节数 / `BATCH` 项数（`TRANSLATE` 须为 `0`） |
| **`RDX` (Out)** | 保留 | 实际移动字节数 / 已处理项数 / 翻译后的 GPA（`TRANSLATE` 失败时返回出错级原始 64 位表项） |
| **`R8` (In)** | 输入结构字节长度（无输入则须为 `0`） | `StarMemorySpace`（`[7:0]`：`0=Own`, `1=Guest`, `2=Host`）`\|` `STAR_MEM_FLAG_*`（`[63:8]`，线性命令可选 `STAR_MEM_FLAG_STRICT_PRESENT`） |
| **`R9` (In)** | 保留为 `0`（仅 `NTOS_TRACK` 可传最大进程上限 `1..=512`） | 目标 `CR3`（GVA/BATCH/CHAIN 传 `0` 表示调用者自身；GPA 须为 `0`） |
| **`RCX` (Out)** | 保留 | `READ/WRITE` 失败或部分读截断时返回 `WalkDiag`；`TRANSLATE` 成功返回剩余连续字节数、失败返回 `WalkDiag`；`CHAIN` 返回最终 GVA（或失败链环地址） |

### 4.2 命令码全表 (`StarCommand`)

| 值 | 宏定义 | 输入缓冲 | 输出缓冲 / 寄存器 | 说明与门禁 |
|---:|---|---|---|---|
| `1` | `STAR_CMD_APIC_DUMP` | 无 | `StarApicDump` (9048 B) | 需 `!restricted` 或 `trusted-guest` |
| `2` | `STAR_CMD_NESTED_DUMP` | 无 | `StarNestedDump` (1912 B) | 需 `!restricted` 或 `trusted-guest` |
| `3` | `STAR_CMD_MACHINE_DUMP` | 无 | `StarMachineDump` (2432 B) | 需 `!restricted` 或 `trusted-guest` |
| `4` | `STAR_CMD_VTPM_DUMP` | 无 | `StarVtpmDump` (536 B) | 需 `!restricted` 或 `trusted-guest` |
| `5` | `STAR_CMD_XHCI_ENUMERATE` | 无 | `StarXhciList` (23360 B) | **R3 常用**，`restricted` 下可用 |
| `6` | `STAR_CMD_XHCI_INJECT` | `StarInjectBlock` (`8 + 40*N` B) | `StarInjectResult` (560 B) | **R3 常用**，`restricted` 下可用 |
| `7` | `STAR_CMD_XHCI_DUMP` | 无 | `StarXhciDump` (11192 B) | 需 `!restricted` 或 `trusted-guest` |
| `8` | `STAR_CMD_NTOS_INITIALIZE` | `StarNtosLayout` (24 B) | `StarNtosTracking` (48 B) | `restricted` 下可用 |
| `9` | `STAR_CMD_NTOS_DUMP` | 无 | `StarNtosDump` (32960 B) | 需 `!restricted` 或 `trusted-guest` |
| `10` | `STAR_CMD_READ_GPA` | 寄存器 | 寄存器 `RDX` | `Own` 始终可用；`Guest`/`Host` 需 `trusted-guest` |
| `11` | `STAR_CMD_WRITE_GPA` | 寄存器 | 寄存器 `RDX` | 同上（禁止写 HV 影子页） |
| `12` | `STAR_CMD_READ_GVA` | 寄存器 | 寄存器 `RDX` | 同上 |
| `13` | `STAR_CMD_WRITE_GVA` | 寄存器 | 寄存器 `RDX` | 同上（无视 Guest PTE R/O 位） |
| `14` | `STAR_CMD_TRANSLATE_GVA` | 寄存器 | `RDX=PA`, `RCX=span` | 同上 |
| `15` | `STAR_CMD_NTOS_TRACK` | 无（`R9` 可选上限） | `StarNtosTracking` (48 B) | 开启 `CR3` 拦截最多 5 秒；`restricted` 下可用 |
| `16` | `STAR_CMD_NTOS_UNTRACK` | 无 | `StarNtosTracking` (48 B) | 提前停止 `CR3` 拦截；`restricted` 下可用 |
| `17` | `STAR_CMD_STOP` | 无 | 无 | 触发蓝屏/崩溃报告停机；需 `trusted-guest` 且 `!no-crash` |
| `18` | `STAR_CMD_HANG` | 无 | 无 | 死循环触发看门狗测试；需 `!no-crash` 且 `trusted-guest` |
| `19` | `STAR_CMD_NTOS_FIND_PROCESS` | `StarNtosProcessQuery` (80 B) | `StarNtosFoundProcess` (216 B) | **R3 常用**（免 PDB 反 DKOM、含完整名与 `image_size`）；`restricted` 下可用 |
| `20` | `STAR_CMD_READ_GVA_BATCH` | 寄存器 + `BatchReadItem[]` | 写回每项 `diag`/`bytes`/`status` | 单次最多 512 项 / 4 MiB（内置 Windows 软页表恢复） |
| `21` | `STAR_CMD_READ_GVA_CHAIN` | 寄存器 + `StarChainReadSpec` | `RDX=bytes`, `RCX=final_gva` | 单次最多 16 跳多级指针解引用（内置 Windows 软页表恢复） |
| `22` | `STAR_CMD_WALK_GVA` | `StarGvaWalkQuery` (24 B) | `StarGvaWalk` (248 B) | 单次输出完整 4/5 级原始表项、原型 PTE、GPA 与 `WalkDiag`；`restricted` 下可用 |
| `23` | `STAR_CMD_NTOS_LIST_PROCESSES` | 无 | `StarNtosProcessList` (69696 B) | **R3 常用**（零 CR3 退出实时进程枚举）；`restricted` 下可用 |

### 4.3 状态码速查 (`StarStatus`)

| 值 | 枚举常量 | 含义与常见排查方向 |
|---:|---|---|
| `0` | `STAR_STATUS_OK` | 调用成功（部分拷贝且首字节成功也返回 `OK`，请看实际字节数） |
| `1` | `STAR_STATUS_VERSION` | 工具与 Hypervisor ABI 版本不一致（重新对齐 `VERSION = 19`） |
| `2` | `STAR_STATUS_UNKNOWN_COMMAND` | 未知命令号（或 `no-crash` 镜像收到 `HANG`） |
| `3` | `STAR_STATUS_MISALIGNED` | 缓冲区/输入结构未按 8 字节对齐（请使用 `STAR_ALIGN8` 或堆分配） |
| `4` | `STAR_STATUS_TOO_SMALL` | 缓冲区/输入结构长度小于 `sizeof` 要求 |
| `5` | `STAR_STATUS_UNREACHABLE` | 目标线性/物理地址未映射，或处于 Guest 未提交页 |
| `6` | `STAR_STATUS_UNWRITABLE` | 试图写入不可写内存（例如 Hypervisor 自留的 `0xFF` 阴影页） |
| `7` | `STAR_STATUS_FAULTED` | **调用方自身的缓冲区未提交物理页（Demand-Zero 缺页）**。`sdk/api.h` 的读写 API 已自动触页并重试一次；大结构体（如 Dump）建议用 `calloc` 或先调用 `star_touch_writable` |
| `8` | `STAR_STATUS_BAD_ARGUMENT` | 保留字段/未使用寄存器非零、长度超 `1 MiB`、批处理超 `512` 项、未知标志位等 |
| `9` | `STAR_STATUS_DENIED` | 当前镜像未启用 `trusted-guest` 却试图访问 `Guest`/`Host` 物理空间或 `STOP` |
| `10` | `STAR_STATUS_NOT_READY` | 依赖的内核/时钟尚未就绪（如内核尚未进入 Long Mode 采集 `LSTAR`/`GS` 或 `NTOS_TRACK` 未先 `INITIALIZE`） |

> 💡 **特别注意 `restricted-hypercall` 模式**：若构建时启用了 `restricted-hypercall` 且**未启用** `trusted-guest`，则 `*_DUMP` 诊断命令及 `STOP` **不会被声明（`claims_admitted == false`）**，这些命令字会直接走入未识别 `VMMCALL` 分支抛出 `#UD`（而非返回 `STATUS_DENIED`）。请勿在受限镜像中直接调用调试 Dump 命令。

---

## 5. 核心功能接入详解

### 5.1 USB / xHCI 隐蔽鼠标注入 (`mouse`)

Star-HV 在 UEFI/OS 启动期接管物理 xHCI 控制器，镜像设备传输环（Shadow Ring），在硬件轮询微帧节拍（MFINDEX 对齐）间隙合成真实格式的 HID 输入报告，因此 OS 与驱动看到的是物理 USB 鼠标硬件发出的中断包。

#### 1) 枚举设备并挑选主鼠标

复合设备（例如带键盘+鼠标辅助 HID 接口的 8K 无线接收器或带宏鼠标模拟接口的机械键盘 `IROK NA87 PRO`）常同时暴露多个鼠标 Target。接入时应当：
- 检查 `list->header.present & STAR_XHCI_PRESENT_LAYER` 是否为真；
- 筛选同时具备 `STAR_MOUSE_FLAG_ATTACHED | STAR_MOUSE_FLAG_INJECTABLE` 的目标；
- 通过 `star_mouse_owner_info()` 排除接口类码为 `0x030101`（Boot Keyboard 键盘辅助鼠标接口）的设备，优先选择 `0x030102`（Boot Mouse）或通用 Report 协议（`STAR_MOUSE_FLAG_REPORT_PROTOCOL`）的真实鼠标；
- 检查 `axes[STAR_AXIS_X]` 范围：`-127..127` 或 `-32767..32767` 等高分辨率鼠标；如果发现某个鼠标范围是固定大绝对坐标系（如绘图板/绝对指针），请避开或按需选择。

```c
StarXhciList *list = (StarXhciList *)calloc(1, sizeof(StarXhciList));
if (star_xhci_enumerate(list) == STAR_STATUS_OK &&
    star_validate_header(&list->header, STAR_MAGIC_XHCI_LIST, sizeof(*list)) == 0 &&
    (list->header.present & STAR_XHCI_PRESENT_LAYER)) {

    StarMouseRecord target;
    if (star_mouse_find_best(list, &target)) {
        const StarDeviceRecord *dev = NULL;
        const StarInterfaceRecord *ifc = NULL;
        star_mouse_owner_info(list, &target, &dev, &ifc);
        printf("Selected mouse %u.%u (VID=%04x PID=%04x class=%06x x:[%d,%d])\n",
               target.place, target.generation,
               dev ? dev->vendor : 0, dev ? dev->product : 0,
               ifc ? ifc->class_code : 0,
               target.axes[STAR_AXIS_X].min, target.axes[STAR_AXIS_X].max);
    }
}
free(list);
```

#### 2) 坐标注入与按键控制（支持 `place.generation` 防热插拔串位）

每个鼠标都由 `(place, generation)` 唯一标识：
- 传入枚举到的 `generation` 时，若途中鼠标拔出重插导致槽位被新设备复用，Star-HV 会拒绝并返回 `STAR_INJECT_STALE_GENERATION (1)`，防止误注入其它设备。需要重新枚举获取新 `generation`。
- 传入 `generation = 0` 则针对当前占据 `place` 的任意鼠标；或设置 `flags |= STAR_EVENT_FLAG_ALL_TARGETS` 广播到全部可注入鼠标。

**按键掩码与常用辅助函数**：
- 按键位：`STAR_MOUSE_BTN_LEFT (1<<0)`、`STAR_MOUSE_BTN_RIGHT (1<<1)`、`STAR_MOUSE_BTN_MIDDLE (1<<2)`、`STAR_MOUSE_BTN_X1 (1<<3)`、`STAR_MOUSE_BTN_X2 (1<<4)`，或 `STAR_MOUSE_BTN(1..32)`。
- `star_mouse_move(place, gen, dx, dy, flags, &ist)`：相对位移（单位为鼠标自身计数 counts）。
- `star_mouse_button(place, gen, set_mask, clear_mask, flags, &ist)`：分别设置按下与松开的按键位（注意在注入 `down` 后务必确保后续配对 `up`，避免按键卡死，或用 `star_mouse_release_all` 一键抬起）。
- `star_mouse_click(place, gen, btn_mask, flags, ist2)`：单次 Hypercall 原子排队“按下 + 抬起”两个步骤。
- `star_mouse_wheel(place, gen, wheel, hwheel, flags, &ist)`：默认单位为**滚轮齿格（detents）**，Star-HV 会自动乘以该鼠标当前激活的 Resolution Multiplier；若传入 `STAR_EVENT_FLAG_RAW_COUNTS`，则直接按设备原始计数注入。

#### 3) 批量轨迹注入（最高 512 事件 / 次）

对于预生成好的弹道/平滑移动序列，可一次性打包到堆分配的 `StarInjectBlock` 中一次提交（无中间锁开销）：

```c
StarInjectBlock *blk = (StarInjectBlock *)calloc(1, sizeof(StarInjectBlock));
StarInjectResult res;

blk->count = 3;
blk->events[0].place = target.place; blk->events[0].generation = target.generation;
blk->events[0].dx = 12; blk->events[0].dy = -4;

blk->events[1].place = target.place; blk->events[1].generation = target.generation;
blk->events[1].buttons_set = STAR_MOUSE_BTN_LEFT;

blk->events[2].place = target.place; blk->events[2].generation = target.generation;
blk->events[2].buttons_clear = STAR_MOUSE_BTN_LEFT;

if (star_xhci_inject(blk, &res) == STAR_STATUS_OK) {
    for (uint32_t i = 0; i < res.count; ++i) {
        if (res.statuses[i] != STAR_INJECT_QUEUED) {
            fprintf(stderr, "Event %u failed: %s\n", i, star_inject_status_name(res.statuses[i]));
        }
    }
}
free(blk);
```

#### 4) xHCI 接入必读的两个硬件行为细节

1. **未建模报告字段模板校准（First-Packet Seeding）**  
   某些游戏鼠标的 HID 报告描述符包含厂商自定义状态字节或电池/DPI 辅助位。为防止在硬件从未发过真实包前注入全零辅助字段而暴露特征，Star-HV 会在收到第一帧真实物理鼠标移动（或操作系统发起的 `GET_REPORT(Input)`）并缓存其原始字节模板后，才正式释放该鼠标的纯合成包（`awaiting_template` 保护）。如果发现刚开机从没碰过鼠标时注入无反应，物理微动一下鼠标或待设备完成枚举后的首次回报即可。
2. **256 步队列容量与合并语义 (`STAR_INJECT_QUEUE_FULL`)**  
   底层 `MotionQueue` 最多保持 **256 步**。纯移动事件在物理端点还未轮询消化前会自动合并进尾部步长，几乎永不溢出；**只有按键变化会关闭当前步长并占用新步长**。如果高频连续发送 `down`/`up` 超出 256 次且端点尚未消费，可能返回 `STAR_INJECT_QUEUE_FULL (3)`（此时位移依然合并排队，仅该次按键变更被拒绝）。

---

### 5.2 Windows 进程查找与 CR3 解析 (`ntos`)

Star-HV 提供两种互补机制来获取目标进程的页表基址（`CR3`）、主模块基址（`SectionBaseAddress`）与 `_EPROCESS` 地址：

#### 方式 A：免 PDB 符号、抗 DKOM 一步解析（`NTOS_FIND_PROCESS`，推荐默认使用）

开机后只需在系统进桌面后有任意内核态退出观察，Star-HV 即会自动从 `IA32_LSTAR` 与 `GS Base (KPCR)` 自校准当前 Windows 内核镜像导出表和结构体偏移，**完全不需要联网下载 `ntkrnlmp.pdb`**！

查找按四级降级策略顺序执行（可通过 `query.flags` 中的 `STAR_NTOS_QUERY_SKIP_*` 选择性跳过任意层）：
1. **`ActiveProcessLinks` (`1`)**：零额外 VMEXIT 遍历系统进程链表；
2. **`PspCidTable` (`2`)**：针对摘链隐藏进程的句柄表恢复（注意：按**进程名**查询时，为防止大型句柄表卡死时钟中断，单次 VM-exit 扫描限制最多 256 个叶子页 / 16,384 槽位；若超限会置 `source == STAR_NTOS_MATCH_TRUNCATED (5)`，此时改为按 **`pid`** 查询可走 $O(1)$ 索引路径直接命中！）；
3. **`KiProcessorBlock` (`3`)**：扫描所有在线逻辑核正在运行的 `_KPRCB.CurrentThread`；
4. **`TrackedTable` (`4`)**：回退查询 Star-HV 硬件 `CR3` 调度观察表。

```c
StarNtosFoundProcess proc;
uint64_t st = star_ntos_find_by_name("cs2.exe", 0, &proc);
if (st == STAR_STATUS_OK &&
    star_validate_header(&proc.header, STAR_MAGIC_NTOS_FOUND, sizeof(proc)) == 0) {
    if (proc.found) {
        printf("Found %.*s (PID=%llu, source=%s)\n"
               "  CR3=0x%llx  Base=0x%llx  EPROCESS=0x%llx\n",
               16, (const char *)proc.image_file_name,
               (unsigned long long)proc.pid,
               star_match_source_name(proc.source),
               (unsigned long long)proc.cr3,
               (unsigned long long)proc.base_address,
               (unsigned long long)proc.object);
        // 若进程运行在反作弊影子页表下，可检查 observed_cr3[0..3]
    } else if (proc.source == STAR_NTOS_MATCH_TRUNCATED) {
        printf("PspCidTable scan budget hit; resolve PID in usermode and call star_ntos_find_by_pid().\n");
    }
}
```

#### 应对反作弊影子页表（Shadow CR3 / `observed_cr3`）

部分内核驱动会拦截目标进程切换并为其加载独立的影子页表（此时 `_KPROCESS.DirectoryTableBase` 仍为原始或被隔离页表，而 CPU 真实载入硬件 `CR3` 寄存器的是影子页表）。
Star-HV 在 `StarNtosFoundProcess` 中同时返回静态 `cr3` 与动态观测数组 `observed_cr3[4]`（最多保留最近 4 个不同页表根：例如内核 `CR3`、KVA Shadow 用户 `CR3`、以及反作弊影子 `CR3`）。

获取 `observed_cr3` 需要激活一次短时硬件 `CR3` 捕获窗口（支持最多 **5 秒** 或捕获满 **`count` 个进程后自动停止**，窗口外**零 CR3 拦截开销**）：

1. 如已知道目标布局（可直接复用 `NTOS_FIND_PROCESS` 自校准返回在 `proc.layout` 里的偏移，甚至都不用下载 PDB！），调用 `star_ntos_initialize(&proc.layout, &trk)`；
2. 调用 `star_ntos_track(0, &trk)`（最多拦截 5 秒）或 `star_ntos_track(16, &trk)`（捕获 16 个进程加载后自动退出拦截）；
3. 随后调用 `star_ntos_find_by_pid(...)` 检查 `observed_cr3[0..3]`，或用 `star_ntos_dump(dump)` 列出全部被捕获进程的 `address_spaces[4]`；
4. 若想立即结束拦截，调用 `star_ntos_untrack(&trk)`。

---

### 5.3 高性能物理/虚拟内存读写、批量读取与指针链 (`memory`)

#### 地址空间选择 (`StarMemorySpace`)

| 常量 | 值 | 适用对象 | 权限要求 |
|---|---:|---|---|
| `STAR_SPACE_OWN` | `0` | 调用方自身 Guest 物理视图（或嵌套 L2 自身的视图） | 所有开启 Hypercall 的构建均允许 |
| `STAR_SPACE_GUEST` | `1` | 直接目标 Guest 物理空间（用于从 L2 读取 L1，或常规操作） | 需 `trusted-guest`（若直接运行在 L1 下等价于 `Own`） |
| `STAR_SPACE_HOST` | `2` | 物理机器真实地址（无视 NPT，最快物理通道，且永不暴露 HV 隐私页） | 需 `trusted-guest` |

> 📌 **最佳实践**：常规读取用户态游戏进程（通过其 `CR3`）时，在默认镜像（含 `trusted-guest`）下可传入 `STAR_SPACE_GUEST` 或 `STAR_SPACE_OWN`（若程序运行在 L1 Windows 下二者等效），读不到被重定向的地址时再排查 `observed_cr3`。注意：`READ_GVA` / `WRITE_GVA` 直接行走目标 `CR3` 页表，**不检查内核/用户权限位，也不受目标页表 Read-Only 保护限制**。

#### 1) 单次读写与地址翻译

```c
// 读取目标进程主模块 MZ/PE 头 (64 字节)
uint8_t pe_hdr[64] = {0};
StarMemoryReply r = star_read_gva(STAR_SPACE_GUEST, proc.cr3, proc.base_address, pe_hdr, sizeof(pe_hdr));
if (r.status == STAR_STATUS_OK && r.bytes_or_pa >= 2 && pe_hdr[0] == 'M' && pe_hdr[1] == 'Z') {
    printf("PE signature verified! Read %llu bytes.\n", (unsigned long long)r.bytes_or_pa);
}

// 地址翻译：获取 GVA 对应的 GPA 以及从该地址起本页还剩多少连续字节
StarMemoryReply tr = star_translate_gva(STAR_SPACE_GUEST, proc.cr3, proc.base_address);
if (tr.status == STAR_STATUS_OK) {
    printf("GPA=0x%llx, contiguous span=%llu bytes\n",
           (unsigned long long)tr.bytes_or_pa,
           (unsigned long long)tr.extent_or_addr);
}
```

#### 2) 批量分散-聚集读 (`READ_GVA_BATCH`) — 实体列表 / 骨骼循环必备

在单次 `VMMCALL` 内共享 32 槽位直接映射页表叶缓存与 4 槽位直通物理窗口，**一次性读取最多 512 项非连续地址（总上限 4 MiB）**，相比循环调用 512 次 `star_read_gva` 可节省超过 **99%** 的 VM-Exit 开销！

```c
typedef struct EntityData { uint32_t health; uint32_t team; float pos[3]; } EntityData;

EntityData entities[64];
StarBatchReadItem items[64];

// 提前 Commit 好接收缓冲区页面，避免触发 FAULTED 二次重入
star_touch_writable(entities, sizeof(entities));
memset(items, 0, sizeof(items));

for (size_t i = 0; i < 64; ++i) {
    items[i].address = entity_addrs[i] + 0x32C; // 目标偏移
    items[i].buffer  = (uint64_t)(uintptr_t)&entities[i];
    items[i].length  = sizeof(EntityData);
}

StarMemoryReply batch_r = star_read_gva_batch(STAR_SPACE_GUEST, proc.cr3, items, 64);
if (batch_r.status == STAR_STATUS_OK) {
    for (size_t i = 0; i < (size_t)batch_r.bytes_or_pa; ++i) {
        if (items[i].status == STAR_STATUS_OK && items[i].bytes == sizeof(EntityData)) {
            // 读取成功
        }
    }
}
```

#### 3) 单次 `VMMCALL` 多级指针链追迹 (`READ_GVA_CHAIN`)

从 `base` 出发按有符号 `offsets[0..depth-1]`（最多 **16 跳**）连续解引用中间指针，并在最后一步叠加最终偏移后直接拷贝 `out_len` 字节返回（也可令 `out=NULL, out_len=0` 仅解析最终地址）：
- **64 位目标**：`chain_flags = 0`；
- **32 位 / WOW64 目标**：`chain_flags = STAR_CHAIN_POINTER_32`（中间解引用按 `uint32_t` 读取并零扩展）；
- **负偏移支持**：`offsets` 为 `int64_t[]`，支持诸如 `-0x20` 等负数结构体偏移；
- **调试排障**：若中间任意一跳遇到空指针或未映射页，会返回 `STAR_STATUS_UNREACHABLE`，且 `reply.extent_or_addr` 直接告诉您**具体卡在哪一跳的目标地址**。

```c
// 等效于: *(uint64_t*)(*(uint64_t*)(base + 0x181A000) + 0x10) + (-0x20) 处的 64 字节数据
const int64_t offsets[] = { 0x181A000LL, 0x10LL, -0x20LL };
uint8_t player_struct[64] = {0};

StarMemoryReply cr = star_read_gva_chain(
    STAR_SPACE_GUEST, proc.cr3, proc.base_address,
    offsets, 3, 0 /* 64-bit */,
    player_struct, sizeof(player_struct));

if (cr.status == STAR_STATUS_OK) {
    printf("Resolved addr=0x%llx, copied %llu bytes.\n",
           (unsigned long long)cr.extent_or_addr,
           (unsigned long long)cr.bytes_or_pa);
} else {
    fprintf(stderr, "Chain broke (%s) at link 0x%llx\n",
            star_status_name(cr.status), (unsigned long long)cr.extent_or_addr);
}
```

#### 4) Demand-Zero 缺页 (`FAULTED`) 与跨空洞读取 (`star_read_gva_exact`)

Windows 新分配的 `malloc`/`VirtualAlloc`/`std::vector` 内存页在第一次写入前仅保留虚拟地址，PTE 处于未提交状态。Star-HV 在拷贝前检测到目标接收缓冲区不可写或未提交时，会精准返回 `STAR_STATUS_FAULTED (7)` 并把已成功部分记录在 `RDX`。
- `sdk/api.h` 中的 `star_read_gpa`/`star_read_gva`/`star_write_*`/`star_read_gva_batch`/`star_read_gva_chain` 均已内置 **Demand-Zero 页自动触发并单次断点续传重试**，调用方几乎零心智负担；
- 当需要读取大于 `1 MiB` 的 PE 镜像或存在未提交空洞的节区时，请直接调用 `star_read_gva_exact()`，它会按 `WalkDiag` 报告的页表层级自动跳过整个 `4 KiB / 2 MiB / 1 GiB / 512 GiB` 未映射子树；
- 仅需只读诊断任意虚拟地址的完整页表链路（含 `MMPTE_TRANSITION`、`MMPTE_PROTOTYPE` / `MI_PTE_LOOKUP_NEEDED` 分类）时，直接调用 `star_walk_gva()`。
- **Windows 软页表自动恢复（ABI v19）**：`READ_GVA` / `READ_GVA_BATCH` / `READ_GVA_CHAIN` / `TRANSLATE_GVA` / `WALK_GVA` 默认自动恢复 Windows 切后台 trim 到 Standby/Modified 的 `MMPTE_TRANSITION`（叶子及被 trim 的页表页）与内联 `MMPTE_PROTOTYPE`；如需纯硬件 `P=1` 模式可传入 `STAR_MEM_FLAG_STRICT_PRESENT`。`WRITE_GVA` 始终严格要求硬件 `P=1`。

---

### 5.4 系统运行态、`vTPM`、`APIC` 与嵌套虚拟化诊断

以下诊断结构体均需先检查返回值 `STAR_STATUS_OK`，再调用 `star_validate_header(&dump->header, MAGIC, sizeof(*dump)) == 0`，并核对 `dump->header.present` 标志位判断哪些子区真实有效：

| 函数 | 结构体 / 魔数 | 用途说明 |
|---|---|---|
| `star_machine_dump(out)` | `StarMachineDump` (`STAR_MAGIC_MACHINE_DUMP`) | 查看 Hypervisor 运行时长、时基源（TSC/HPET/PMTimer）、当前核 VM-Exit 按退出码统计、全局 Hypercall 返回计数及预留内存池分配余量 |
| `star_vtpm_dump(out)` | `StarVtpmDump` (`STAR_MAGIC_VTPM_DUMP`) | 查看 TPM 2.0 接管结果（`Presented`/`Kept`/`Partial`）、Enclave 向量特征（AVX2/AVX-512）、CRB 寄存器状态及调度延迟 |
| `star_apic_dump(out)` | `StarApicDump` (`STAR_MAGIC_APIC_DUMP`) | 检查当前逻辑核的模拟 LAPIC、物理 LAPIC、AVIC/x2AVIC 加速标志位及 Backing Page / 物理逻辑转发表 |
| `star_nested_dump(out)` | `StarNestedDump` (`STAR_MAGIC_NESTED_DUMP`) | 从 L1 或 L2 内核读取嵌套 SVM 状态、L2 Slot 与组合 NPT 根及嵌套 Exit 计数 |
| `star_xhci_dump(out)` | `StarXhciDump` (`STAR_MAGIC_XHCI_DUMP`) | 排障神器：列出每个 xHCI 控制器的接管阶段与失败原因（`reason`）、17 项运行计数器与最近 48 条环形日志（`JournalEntry`） |
| `star_stop()` | 无 | 主动触发可控停机（仅 `trusted-guest && !no-crash` 构建可用） |

---

## 6. 编译特性与权限门禁对照表

不同构建配置下 Star-HV 对上述接口的开放范围如下：

| `hv-core` Feature | 默认状态 | 对 Hypercall 接入的影响 |
|---|:---:|---|
| `default` | **On** | 开启全功能：`nested`、`vtpm`、`xhci`、`quiet`、`no-crash`、`trusted-guest` |
| `xhci` | **On** | 未开启时 `XHCI_ENUMERATE`/`XHCI_DUMP` 返回无 `LAYER` 标志；`XHCI_INJECT` 返回 `UnknownTarget` |
| `vtpm` | **On** | 未开启时 `VTPM_DUMP` 仅写 Header（`present = 0`） |
| `nested` | **On** | 未开启时 `NESTED_DUMP` 仅写 Header（`present = 0`） |
| `trusted-guest` | **On** | 关闭后：`STAR_SPACE_GUEST`/`HOST` 与 `STOP` 返回 `STAR_STATUS_DENIED (9)`，仅允许 `STAR_SPACE_OWN` |
| `restricted-hypercall` | Off | 开放 R0/R3 实用操作（`READ/WRITE/TRANSLATE/BATCH/CHAIN`、`XHCI_ENUMERATE/INJECT`、`NTOS_INITIALIZE/TRACK/UNTRACK/FIND_PROCESS`），并将全部 `*_DUMP` 与 `STOP` 锁定在 `trusted-guest` 下（未授权时直接抛出 `#UD`） |
| `no-hypercall` | Off | 彻底编译移除 VMMCALL 分发并在启动后取消 `VMMCALL` 拦截，所有调用直接触发 `#UD` |
| `no-crash` | **On** | `STAR_CMD_STOP` 返回 `DENIED`，`STAR_CMD_HANG` 未编译返回 `UNKNOWN_COMMAND` |

---

## 7. 端到端实战示例（C++17）

下面演示一个完整的 C++17 外部读取 + 鼠标注入工具流程：

```cpp
// 编译示例 (Windows MSVC /guard:cf):
//   ml64 /nologo /c star_vmmcall.asm
//   cl /nologo /std:c++17 /W4 /O2 /guard:cf /DSTAR_HV_USE_EXTERNAL_ASM demo.cpp star_vmmcall.obj
// 或直接纯头文件编译 (Clang++):
//   clang++ -std=c++17 -O2 demo.cpp -o demo.exe

#include "api.h"
#include <cstdio>
#include <memory>

int main() {
    // 1. 安全检测 Star-HV 是否激活（未激活时不会崩溃）
#if defined(_MSC_VER) && defined(_WIN32)
    if (!star_probe_seh()) {
        std::fprintf(stderr, "Star-HV not detected.\n");
        return 1;
    }
#endif

    // 2. 免符号直接定位目标进程（内置反 DKOM 降级链）
    StarNtosFoundProcess target{};
    if (star_ntos_find_by_name("cs2.exe", 0, &target) != STAR_STATUS_OK ||
        star_validate_header(&target.header, STAR_MAGIC_NTOS_FOUND, sizeof(target)) != 0 ||
        !target.found) {
        std::fprintf(stderr, "Target process not found (source=%s).\n",
                     star_match_source_name(target.source));
        return 1;
    }
    std::printf("[+] cs2.exe PID=%llu CR3=0x%llx Base=0x%llx\n",
                (unsigned long long)target.pid,
                (unsigned long long)target.cr3,
                (unsigned long long)target.base_address);

    // 3. 单次 VMMCALL 追迹多级指针并读取结构（示例偏移）
    const int64_t chain_offsets[] = { 0x1000LL, 0x20LL };
    uint64_t entity_ptr = 0;
    StarMemoryReply chain_res = star_read_gva_chain(
        STAR_SPACE_GUEST, target.cr3, target.base_address,
        chain_offsets, 2, 0, &entity_ptr, sizeof(entity_ptr));
    if (chain_res.status == STAR_STATUS_OK) {
        std::printf("[+] Resolved pointer @ 0x%llx -> 0x%llx\n",
                    (unsigned long long)chain_res.extent_or_addr,
                    (unsigned long long)entity_ptr);
    }

    // 4. 枚举接管的 USB 鼠标并自动避开机械键盘自带的模拟鼠标接口
    auto xhci_list = std::make_unique<StarXhciList>();
    if (star_xhci_enumerate(xhci_list.get()) != STAR_STATUS_OK ||
        star_validate_header(&xhci_list->header, STAR_MAGIC_XHCI_LIST, sizeof(*xhci_list)) != 0) {
        std::fprintf(stderr, "xHCI enumerate failed.\n");
        return 1;
    }

    StarMouseRecord mouse{};
    if (!star_mouse_find_best(xhci_list.get(), &mouse)) {
        std::fprintf(stderr, "No injectable physical mouse found.\n");
        return 1;
    }

    // 5. 注入平滑相对位移 (+10, -5) 并点击左键
    uint8_t inj_status = 0;
    if (star_mouse_move(mouse.place, mouse.generation, 10, -5, 0, &inj_status) == STAR_STATUS_OK) {
        std::printf("[+] Mouse move -> %s\n", star_inject_status_name(inj_status));
    }

    uint8_t click_status[2]{};
    if (star_mouse_click(mouse.place, mouse.generation, STAR_MOUSE_BTN_LEFT, 0, click_status) == STAR_STATUS_OK) {
        std::printf("[+] Mouse click -> down:%s up:%s\n",
                    star_inject_status_name(click_status[0]),
                    star_inject_status_name(click_status[1]));
    }
    return 0;
}
```

---

## 8. 常见接入陷阱与排查清单

1. **返回 `STAR_STATUS_MISALIGNED (3)`**  
   输入/输出结构地址未按 **8 字节**对齐。若使用裸字节缓冲池强转，请确保分配首地址按 `8` 字节对齐，或直接使用 `sdk/api.h` 内嵌 `STAR_ALIGN8` 的类型声明。
2. **返回 `STAR_STATUS_NOT_READY (10)`（调用 `NTOS_FIND_PROCESS` 时）**  
   OS 启动最早期尚无足够内核退出使 `LSTAR` / `GS` 自校准就绪。通常等待几十毫秒或稍作重试即可完成自动校准；若调用 `NTOS_TRACK` 返回该码则表明忘记先调用 `NTOS_INITIALIZE`。
3. **鼠标 `star_mouse_move` 返回 `QUEUED` 但屏幕光标没动**  
   - 检查是否选错了设备（如选中了带 3 键辅助报告的机械键盘、或选了绝对坐标 `-32768..32767` 的副通道导致计数增量仅占画布万分之一）；
   - 检查目标鼠标是否尚未触发首次硬件包校准（`awaiting_template`：微动一下物理鼠标完成模板采集）；
   - 使用 `star_xhci_dump()` 查看目标控制器的 `phase` 是否为 `STAR_XHCI_PHASE_RUNNING (2)` 以及端点 `handling` 是否为 `STAR_EP_HANDLING_EMULATED (3)`。
4. **开启 MSVC `/guard:cf` 后程序运行时闪退 `0xC0000409`**  
   请确认编译时已定义 `-DSTAR_HV_USE_EXTERNAL_ASM` 并将 `ml64` 汇编后的 [`star_vmmcall.asm`](star_vmmcall.asm) 一并链接。
5. **批量读取某一项失败**  
   `star_read_gva_batch` 整体返回 `STAR_STATUS_OK` 时，请检查返回项数 `reply.bytes_or_pa` 并**逐项校验 `items[i].status == STAR_STATUS_OK && items[i].bytes == items[i].length`**——目标进程页被换出或某实体地址无效只影响对应子项的 `items[i].status`，不会中断同一批中其它有效实体的读取。
