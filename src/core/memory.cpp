#include "core/memory.hpp"
#include <algorithm>

namespace star::core {

MemoryAccessor::MemoryAccessor(Cr3Resolver& cr3Resolver)
    : resolver_(cr3Resolver) {}

void MemoryAccessor::onReadFailure() {
    uint32_t fails = consecutiveFailures_.fetch_add(1, std::memory_order_relaxed) + 1;
    // 连续 32 次读取失败时检查目标是否发生轮换根切换
    if (fails >= 32) {
        consecutiveFailures_.store(0, std::memory_order_relaxed);
        resolver_.revalidateOrRotate();
    }
}

size_t MemoryAccessor::readExact(uint64_t addr, void* out, size_t len) {
    if (!out || len == 0 || !isValidUserPtr(addr, len)) return 0;
    uint64_t cr3 = resolver_.activeCr3();
    if (cr3 == 0) return 0;

    uint64_t lastStatus = STAR_STATUS_OK;
    size_t got = star_read_gva_exact(STAR_SPACE_GUEST, cr3, addr, out, len, &lastStatus);
    totalReads_.fetch_add(1, std::memory_order_relaxed);
    if (got == 0 && lastStatus != STAR_STATUS_OK) {
        onReadFailure();
    } else if (got > 0) {
        consecutiveFailures_.store(0, std::memory_order_relaxed);
    }
    return got;
}

bool MemoryAccessor::readChain(uint64_t base,
                               const int64_t* offsets,
                               size_t depth,
                               void* out,
                               size_t outLen) {
    if (!isValidUserPtr(base, 8)) return false;
    uint64_t cr3 = resolver_.activeCr3();
    if (cr3 == 0) return false;

    StarMemoryReply r = star_read_gva_chain(
        STAR_SPACE_GUEST, cr3, base, offsets, depth, 0, out, outLen);
    totalReads_.fetch_add(1, std::memory_order_relaxed);

    if (r.status == STAR_STATUS_OK && r.bytes_or_pa == outLen) {
        consecutiveFailures_.store(0, std::memory_order_relaxed);
        return true;
    }
    onReadFailure();
    return false;
}

bool MemoryAccessor::readBatch(std::vector<StarBatchReadItem>& items) {
    if (items.empty()) return true;
    uint64_t cr3 = resolver_.activeCr3();
    if (cr3 == 0) return false;

    size_t offset = 0;
    while (offset < items.size()) {
        // 同时受 STAR_MAX_BATCH_ITEMS (512) 与 STAR_MAX_BATCH_BYTES (4 MiB) 约束分片
        size_t count = 0;
        size_t aggBytes = 0;
        while (offset + count < items.size() && count < STAR_MAX_BATCH_ITEMS) {
            size_t len = items[offset + count].length;
            if (count > 0 && aggBytes + len > STAR_MAX_BATCH_BYTES) break;
            aggBytes += len;
            ++count;
        }
        StarMemoryReply r = star_read_gva_batch(
            STAR_SPACE_GUEST, cr3, items.data() + offset, count);
        totalBatchCalls_.fetch_add(1, std::memory_order_relaxed);
        if (r.status != STAR_STATUS_OK) {
            onReadFailure();
            return false;
        }
        offset += count;
    }
    consecutiveFailures_.store(0, std::memory_order_relaxed);
    return true;
}

bool MemoryAccessor::readCString(uint64_t addr, char* out, size_t maxLen) {
    if (!out || maxLen == 0 || !isValidUserPtr(addr, 1)) return false;
    std::memset(out, 0, maxLen);
    uint64_t cr3 = resolver_.activeCr3();
    if (cr3 == 0) return false;

    size_t toRead = (std::min)(maxLen - 1, static_cast<size_t>(256));
    StarMemoryReply r = star_read_gva(STAR_SPACE_GUEST, cr3, addr, out, toRead);
    totalReads_.fetch_add(1, std::memory_order_relaxed);
    if (r.status != STAR_STATUS_OK || r.bytes_or_pa == 0) return false;
    out[maxLen - 1] = '\0';
    return true;
}

} // namespace star::core
