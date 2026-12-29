#pragma once

#include "api.h"
#include "core/cr3_resolver.hpp"
#include <atomic>
#include <cstdint>
#include <cstring>
#include <vector>

namespace star::core {

/// 用户态虚拟地址白名单校验（防止把 NULL / 内核态 / 溢出地址发给 Hypervisor）
inline bool isValidUserPtr(uint64_t ptr, size_t size = 1) {
    if (ptr < 0x10000ULL) return false;
    if (ptr > 0x00007FFFFFFFFFFFULL) return false;
    if (size == 0) return false;
    if (ptr + size < ptr) return false;
    if (ptr + size > 0x00007FFFFFFFFFFFULL) return false;
    return true;
}

/**
 * @brief 高性能 Star-HV 内存读写封装
 *
 * - 支持单次读取、跨空洞大块读取 (readExact)、多级指针链 (readChain)、
 *   以及自动按 512 项分片的散射-聚集批读 (readBatch)。
 * - 若遇到连续多轮读取失败，可自动触发 Cr3Resolver::revalidateOrRotate() 应对轮换根。
 */
class MemoryAccessor {
public:
    explicit MemoryAccessor(Cr3Resolver& cr3Resolver);

    /// 读固定大小 POD 类型
    template <typename T>
    bool read(uint64_t addr, T& out) {
        if (!isValidUserPtr(addr, sizeof(T))) return false;
        uint64_t cr3 = resolver_.activeCr3();
        if (cr3 == 0) return false;
        StarMemoryReply r = star_read_gva(STAR_SPACE_GUEST, cr3, addr, &out, sizeof(T));
        if (r.status == STAR_STATUS_OK && r.bytes_or_pa == sizeof(T)) {
            consecutiveFailures_.store(0, std::memory_order_relaxed);
            totalReads_.fetch_add(1, std::memory_order_relaxed);
            return true;
        }
        onReadFailure();
        return false;
    }

    /// 读取任意长度（支持 >1 MiB 与未提交页空洞跳过）
    size_t readExact(uint64_t addr, void* out, size_t len);

    /// 单次 VMMCALL 解析最多 16 跳指针链并拷出末级数据
    bool readChain(uint64_t base,
                   const int64_t* offsets,
                   size_t depth,
                   void* out,
                   size_t outLen);

    /// 散射-聚集批量读（自动按 STAR_MAX_BATCH_ITEMS=512 与 4 MiB 上限分片）
    bool readBatch(std::vector<StarBatchReadItem>& items);

    /// 读取以 '\0' 结尾的 ASCII 字符串
    bool readCString(uint64_t addr, char* out, size_t maxLen);

    /// 统计信息
    uint64_t totalReads() const { return totalReads_.load(std::memory_order_relaxed); }
    uint64_t totalBatchCalls() const { return totalBatchCalls_.load(std::memory_order_relaxed); }

private:
    void onReadFailure();

    Cr3Resolver& resolver_;
    std::atomic<uint64_t> totalReads_{0};
    std::atomic<uint64_t> totalBatchCalls_{0};
    std::atomic<uint32_t> consecutiveFailures_{0};
};

} // namespace star::core
