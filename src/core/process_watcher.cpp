#include "core/process_watcher.hpp"
#include <cstring>
#include <utility>

namespace star::core {

ProcessWatcher::ProcessWatcher(std::string targetProcessName)
    : processName_(std::move(targetProcessName)) {}

bool ProcessWatcher::attach(Cr3Resolver& resolver, MemoryAccessor& mem) {
    if (!resolver.resolveByName(processName_, true)) {
        std::lock_guard<std::mutex> lk(mutex_);
        attached_ = false;
        return false;
    }
    auto info = resolver.info();
    if (!parseRemotePe(mem, info.baseAddress)) {
        std::lock_guard<std::mutex> lk(mutex_);
        attached_ = false;
        return false;
    }
    std::lock_guard<std::mutex> lk(mutex_);
    attached_ = true;
    lastTrackRefresh_ = std::chrono::steady_clock::now();
    return true;
}

bool ProcessWatcher::verifyAlive(Cr3Resolver& resolver) {
    {
        std::lock_guard<std::mutex> lk(mutex_);
        if (!attached_) return false;
    }
    auto info = resolver.info();
    if (info.pid == 0 || info.baseAddress == 0) {
        reset();
        return false;
    }

    // 通过 NTOS 查找验证 PID 仍存在
    StarNtosFoundProcess probe{};
    if (star_ntos_find_by_pid(info.pid, 0, &probe) != STAR_STATUS_OK || !probe.found) {
        reset();
        return false;
    }

    // 每 2 秒触发一次轻量硬件 CR3 捕获（35ms 窗口），防止 EA Javelin 静默轮换根后读到旧页表冻结坐标
    bool forceRefresh = false;
    {
        std::lock_guard<std::mutex> lk(mutex_);
        const auto now = std::chrono::steady_clock::now();
        if (lastTrackRefresh_.time_since_epoch().count() == 0 ||
            (now - lastTrackRefresh_) >= std::chrono::seconds(2)) {
            forceRefresh = true;
            lastTrackRefresh_ = now;
        }
    }

    // 进一步验证目标进程可读取（同时自动应对静默轮换根）
    if (!resolver.revalidateOrRotate(forceRefresh, false, 35)) {
        reset();
        return false;
    }
    return true;
}

bool ProcessWatcher::parseRemotePe(MemoryAccessor& mem, uint64_t baseAddress) {
    uint8_t hdr[0x1000] = {};
    if (mem.readExact(baseAddress, hdr, sizeof(hdr)) < 0x200) {
        return false;
    }
    if (hdr[0] != 'M' || hdr[1] != 'Z') return false;

    uint32_t lfanew = 0;
    std::memcpy(&lfanew, hdr + 0x3C, sizeof(lfanew));
    if (lfanew + 0x100 > sizeof(hdr)) return false;
    if (hdr[lfanew] != 'P' || hdr[lfanew + 1] != 'E' || hdr[lfanew + 2] != 0 || hdr[lfanew + 3] != 0) {
        return false;
    }

    ModulePeInfo info{};
    info.baseAddress = baseAddress;
    uint16_t numSec = 0, optSize = 0;
    std::memcpy(&numSec, hdr + lfanew + 6, 2);
    std::memcpy(&info.timeDateStamp, hdr + lfanew + 8, 4);
    std::memcpy(&optSize, hdr + lfanew + 20, 2);
    std::memcpy(&info.sizeOfImage, hdr + lfanew + 0x50, 4);
    std::memcpy(&info.checkSum, hdr + lfanew + 0x58, 4);

    size_t secOff = static_cast<size_t>(lfanew) + 24 + optSize;
    for (uint16_t i = 0; i < numSec && secOff + 40 <= sizeof(hdr); ++i, secOff += 40) {
        char nm[9] = {};
        std::memcpy(nm, hdr + secOff, 8);
        PeSectionInfo sec{};
        sec.name = nm;
        std::memcpy(&sec.virtualSize, hdr + secOff + 8, 4);
        std::memcpy(&sec.virtualAddress, hdr + secOff + 12, 4);
        std::memcpy(&sec.rawSize, hdr + secOff + 16, 4);
        std::memcpy(&sec.rawAddress, hdr + secOff + 20, 4);
        std::memcpy(&sec.characteristics, hdr + secOff + 36, 4);
        info.sections.push_back(std::move(sec));
    }

    info.valid = true;
    std::lock_guard<std::mutex> lk(mutex_);
    peInfo_ = std::move(info);
    return true;
}

} // namespace star::core
