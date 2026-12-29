#include "core/cr3_resolver.hpp"
#include <Windows.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>

namespace star::core {

bool Cr3Resolver::verifyCr3WithPe(uint64_t cr3, uint64_t baseAddress, uint32_t& outImageSize) const {
    if (cr3 == 0 || baseAddress == 0) return false;

    uint8_t dos[64] = {};
    StarMemoryReply r = star_read_gva(STAR_SPACE_GUEST, cr3, baseAddress, dos, sizeof(dos));
    if (r.status != STAR_STATUS_OK || r.bytes_or_pa < sizeof(dos)) return false;
    if (dos[0] != 'M' || dos[1] != 'Z') return false;

    uint32_t lfanew = 0;
    std::memcpy(&lfanew, dos + 0x3C, sizeof(lfanew));
    if (lfanew < 0x40 || lfanew > 0xF00) return false;

    uint8_t nt[96] = {};
    r = star_read_gva(STAR_SPACE_GUEST, cr3, baseAddress + lfanew, nt, sizeof(nt));
    if (r.status != STAR_STATUS_OK || r.bytes_or_pa < 88) return false;
    if (nt[0] != 'P' || nt[1] != 'E' || nt[2] != 0 || nt[3] != 0) return false;

    uint32_t sizeOfImage = 0;
    std::memcpy(&sizeOfImage, nt + 80, sizeof(sizeOfImage));
    if (sizeOfImage < 0x1000u || sizeOfImage > 0x80000000u) return false;

    outImageSize = sizeOfImage;
    return true;
}

bool Cr3Resolver::selectBestFromProc(const StarNtosFoundProcess& proc,
                                     uint64_t& outCr3,
                                     uint32_t& outSize) const {
    // 优先验证 observed_cr3（若存在多个不同页表根，影子 CR3 通常在后位或首位）
    // 先尝试静态 cr3，再遍历 observed_cr3[0..3]
    std::vector<uint64_t> candidates;
    candidates.reserve(1 + STAR_NTOS_ADDRESS_SPACES);

    auto pushUnique = [&](uint64_t v) {
        if (v == 0) return;
        if (std::find(candidates.begin(), candidates.end(), v) == candidates.end()) {
            candidates.push_back(v);
        }
    };

    // 若静态 cr3 已失效但 observed_cr3 有值，优先保留稳定可访问者；
    // 先测 observed_cr3[1..3] 再测 [0] 与 staticCr3，确保被影子页表遮蔽时直接切入真实硬件根
    for (uint32_t i = 1; i < STAR_NTOS_ADDRESS_SPACES; ++i) {
        pushUnique(proc.observed_cr3[i]);
    }
    pushUnique(proc.observed_cr3[0]);
    pushUnique(proc.cr3);

    for (uint64_t cand : candidates) {
        uint32_t sz = 0;
        if (verifyCr3WithPe(cand, proc.base_address, sz)) {
            outCr3 = cand;
            outSize = sz;
            return true;
        }
    }
    return false;
}

bool Cr3Resolver::resolveByName(const std::string& processName, bool enableTrackFallback) {
    StarNtosFoundProcess proc{};
    uint64_t st = star_ntos_find_by_name(processName.c_str(), 0, &proc);
    if (st != STAR_STATUS_OK ||
        star_validate_header(&proc.header, STAR_MAGIC_NTOS_FOUND, sizeof(proc)) != 0 ||
        !proc.found) {
        std::lock_guard<std::mutex> lk(mutex_);
        diag_.lastEvent = "未找到目标进程: " + processName;
        return false;
    }

    uint64_t bestCr3 = 0;
    uint32_t peSize = proc.image_size;
    bool ok = selectBestFromProc(proc, bestCr3, peSize);

    // 若静态 CR3 被反作弊抹除/隔离导致 PE 验真失败，开启短时硬件 CR3 捕获窗口
    if (!ok && enableTrackFallback) {
        {
            std::lock_guard<std::mutex> lk(mutex_);
            info_.pid = proc.pid;
            info_.baseAddress = proc.base_address;
            info_.ntosLayout = proc.layout;
            info_.imageName = processName;
        }
        if (captureShadowCr3(16, 300)) {
            return true;
        }
    }

    std::lock_guard<std::mutex> lk(mutex_);
    info_.pid = proc.pid;
    info_.baseAddress = proc.base_address;
    info_.imageSize = peSize;
    info_.staticCr3 = proc.cr3;
    info_.activeCr3 = ok ? bestCr3 : proc.cr3;
    info_.matchSource = proc.source;
    info_.ntosLayout = proc.layout;
    info_.imageName = processName;
    for (uint32_t i = 0; i < STAR_NTOS_ADDRESS_SPACES; ++i) {
        info_.observedCr3[i] = proc.observed_cr3[i];
    }

    diag_.activeCr3 = info_.activeCr3;
    diag_.staticCr3 = info_.staticCr3;
    diag_.observedCr3 = info_.observedCr3;
    diag_.usingShadowCr3 = (info_.activeCr3 != 0 && info_.activeCr3 != info_.staticCr3);
    diag_.lastEvent = ok
        ? (diag_.usingShadowCr3 ? "已锁定影子 CR3 并通过 PE 验真" : "已锁定标准 CR3 并通过 PE 验真")
        : "PE 验真失败（目标可能处于保护态或刚启动）";
    return ok;
}

bool Cr3Resolver::captureShadowCr3(uint64_t maxTrackedProcesses, uint32_t waitMs) {
    TargetProcessInfo snapshot;
    {
        std::lock_guard<std::mutex> lk(mutex_);
        snapshot = info_;
    }
    if (snapshot.pid == 0) return false;

    StarNtosTracking trk{};
    if (!ntosInitialized_) {
        uint64_t initSt = star_ntos_initialize(&snapshot.ntosLayout, &trk);
        if (initSt != STAR_STATUS_OK) {
            std::lock_guard<std::mutex> lk(mutex_);
            diag_.lastEvent = std::string("star_ntos_initialize 失败: ") + star_status_name(initSt);
            return false;
        }
        ntosInitialized_ = true;
    }

    // 启动短时硬件 CR3 追踪窗口（到达数量或超时 5s 自动停止，窗口外零性能损耗）
    uint64_t trkSt = star_ntos_track(maxTrackedProcesses, &trk);
    if (trkSt != STAR_STATUS_OK) {
        std::lock_guard<std::mutex> lk(mutex_);
        diag_.lastEvent = std::string("star_ntos_track 失败: ") + star_status_name(trkSt);
        return false;
    }

    {
        std::lock_guard<std::mutex> lk(mutex_);
        diag_.trackWindows++;
    }

    // 等待目标线程发生调度以捕获真实硬件 CR3
    Sleep(waitMs);
    star_ntos_untrack(&trk);

    StarNtosFoundProcess refreshed{};
    uint64_t st = star_ntos_find_by_pid(snapshot.pid, 0, &refreshed);
    if (st != STAR_STATUS_OK || !refreshed.found) {
        return false;
    }

    uint64_t bestCr3 = 0;
    uint32_t peSize = refreshed.image_size;
    bool ok = selectBestFromProc(refreshed, bestCr3, peSize);

    // 若 observed_cr3 未命中，进一步遍历 StarNtosDump 的 address_spaces[4]
    if (!ok) {
        auto dump = std::make_unique<StarNtosDump>();
        if (star_ntos_dump(dump.get()) == STAR_STATUS_OK &&
            star_validate_header(&dump->header, STAR_MAGIC_NTOS_DUMP, sizeof(*dump)) == 0) {
            for (uint32_t i = 0; i < STAR_NTOS_MAX_PROCESSES && !ok; ++i) {
                const auto& p = dump->processes[i];
                if (p.id == snapshot.pid || p.base_address == snapshot.baseAddress) {
                    for (uint32_t k = 0; k < STAR_NTOS_ADDRESS_SPACES; ++k) {
                        uint32_t sz = 0;
                        if (verifyCr3WithPe(p.address_spaces[k], snapshot.baseAddress, sz)) {
                            bestCr3 = p.address_spaces[k];
                            peSize = sz;
                            ok = true;
                            break;
                        }
                    }
                }
            }
        }
    }

    std::lock_guard<std::mutex> lk(mutex_);
    info_.staticCr3 = refreshed.cr3;
    for (uint32_t i = 0; i < STAR_NTOS_ADDRESS_SPACES; ++i) {
        info_.observedCr3[i] = refreshed.observed_cr3[i];
    }
    if (ok) {
        if (info_.activeCr3 != bestCr3) diag_.rotationCount++;
        info_.activeCr3 = bestCr3;
        info_.imageSize = peSize;
    }
    diag_.activeCr3 = info_.activeCr3;
    diag_.staticCr3 = info_.staticCr3;
    diag_.observedCr3 = info_.observedCr3;
    diag_.usingShadowCr3 = (info_.activeCr3 != 0 && info_.activeCr3 != info_.staticCr3);
    diag_.lastEvent = ok ? "硬件追踪窗口成功捕获有效 CR3" : "追踪窗口未发现可用 CR3";
    return ok;
}

bool Cr3Resolver::revalidateOrRotate() {
    TargetProcessInfo snap;
    {
        std::lock_guard<std::mutex> lk(mutex_);
        snap = info_;
    }
    if (snap.pid == 0 || snap.baseAddress == 0) return false;

    uint32_t dummySz = 0;
    if (verifyCr3WithPe(snap.activeCr3, snap.baseAddress, dummySz)) {
        return true; // 当前 CR3 依然有效，无需轮换
    }

    // 当前 CR3 已失效（目标发生轮换根切换）：先按 PID 重取一次并验真，失败再开启追踪窗口
    StarNtosFoundProcess proc{};
    if (star_ntos_find_by_pid(snap.pid, 0, &proc) == STAR_STATUS_OK && proc.found) {
        uint64_t nextCr3 = 0;
        uint32_t sz = 0;
        if (selectBestFromProc(proc, nextCr3, sz)) {
            std::lock_guard<std::mutex> lk(mutex_);
            if (info_.activeCr3 != nextCr3) diag_.rotationCount++;
            info_.activeCr3 = nextCr3;
            info_.staticCr3 = proc.cr3;
            info_.imageSize = sz;
            for (uint32_t i = 0; i < STAR_NTOS_ADDRESS_SPACES; ++i) {
                info_.observedCr3[i] = proc.observed_cr3[i];
            }
            diag_.activeCr3 = info_.activeCr3;
            diag_.staticCr3 = info_.staticCr3;
            diag_.observedCr3 = info_.observedCr3;
            diag_.usingShadowCr3 = (info_.activeCr3 != info_.staticCr3);
            diag_.lastEvent = "检测到根失效，已热切换到新 CR3";
            return true;
        }
    }

    return captureShadowCr3(16, 200);
}

uint64_t Cr3Resolver::activeCr3() const {
    std::lock_guard<std::mutex> lk(mutex_);
    return info_.activeCr3;
}

TargetProcessInfo Cr3Resolver::info() const {
    std::lock_guard<std::mutex> lk(mutex_);
    return info_;
}

Cr3Diagnostics Cr3Resolver::diagnostics() const {
    std::lock_guard<std::mutex> lk(mutex_);
    return diag_;
}

} // namespace star::core
