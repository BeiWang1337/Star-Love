#include "core/cr3_resolver.hpp"
#include "game/offsets.hpp"
#include <Windows.h>
#include <algorithm>
#include <cmath>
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

Cr3Resolver::CandidateScore Cr3Resolver::scoreCandidateCr3(
    uint64_t cr3, uint64_t baseAddress, uint64_t staticCr3) const {
    CandidateScore res{};
    if (!verifyCr3WithPe(cr3, baseAddress, res.imageSize)) {
        return res;
    }
    res.peOk = true;
    res.score = 1;

    // 1. 强优先选择非 _KPROCESS.DirectoryTableBase 的硬件影子 CR3
    //    反作弊常将静态 DTB 设为保留了 PE 头与 ViewMatrix 的诱饵/半映射表，
    //    而 observed_cr3[0] 与 [1] 在多核间可能发生顺序对调，绝不能因索引顺序误选 staticCr3。
    if (staticCr3 != 0 && cr3 != staticCr3) {
        res.score += 100;
    }

    // 2. 用动态游戏数据页验真（LocalPlayer -> *entOriginPtr 与 ENTITY_LIST 首段页）：
    //    静态 DTB 与部分被隔离页表能通过 MZ+PE，但在读 *originPtr / ENTITY_LIST 时返回不可达或全零。
    const auto off = star::game::OffsetStore::instance().snapshot();
    if (off.localPlayer != 0) {
        uint64_t lp = 0;
        StarMemoryReply rLp = star_read_gva(
            STAR_SPACE_GUEST, cr3, baseAddress + off.localPlayer, &lp, sizeof(lp));
        if (rLp.status == STAR_STATUS_OK && rLp.bytes_or_pa == sizeof(lp) &&
            lp >= 0x10000ULL && lp < 0x00007FFFFFFFFFFFULL) {
            res.score += 10;

            uint64_t originPtr = 0;
            StarMemoryReply rOp = star_read_gva(
                STAR_SPACE_GUEST, cr3, lp + off.entOriginPtr, &originPtr, sizeof(originPtr));
            if (rOp.status == STAR_STATUS_OK && rOp.bytes_or_pa == sizeof(originPtr) &&
                originPtr >= 0x10000ULL && originPtr < 0x00007FFFFFFFFFFFULL) {
                res.score += 10;

                float org[3] = {};
                StarMemoryReply rOrg = star_read_gva(
                    STAR_SPACE_GUEST, cr3, originPtr, org, sizeof(org));
                if (rOrg.status == STAR_STATUS_OK && rOrg.bytes_or_pa == sizeof(org) &&
                    std::isfinite(org[0]) && std::isfinite(org[1]) && std::isfinite(org[2])) {
                    res.score += 20;
                    if (std::fabs(org[0]) > 1e-3f ||
                        std::fabs(org[1]) > 1e-3f ||
                        std::fabs(org[2]) > 1e-3f) {
                        res.score += 40;
                        res.dynamicOk = true;
                    }
                }
            }
        }
    }

    // 3. 抽检 ENTITY_LIST 前 64 槽是否存在非空实体指针（静态 CR3 通常整页不可达/全零）
    if (off.entityList != 0) {
        struct RawEntSlot { uint64_t ptr; uint64_t pad[3]; };
        RawEntSlot slots[64]{};
        StarMemoryReply rEl = star_read_gva(
            STAR_SPACE_GUEST, cr3, baseAddress + off.entityList, slots, sizeof(slots));
        if (rEl.status == STAR_STATUS_OK && rEl.bytes_or_pa >= sizeof(slots)) {
            int nonNull = 0;
            for (const auto& s : slots) {
                if (s.ptr >= 0x10000ULL && s.ptr < 0x00007FFFFFFFFFFFULL) {
                    ++nonNull;
                }
            }
            if (nonNull > 0) {
                res.score += 15;
                res.dynamicOk = true;
            }
        }
    }

    return res;
}

bool Cr3Resolver::selectBestFromCandidates(
    const StarNtosFoundProcess& proc,
    const std::vector<uint64_t>& extraCandidates,
    const std::array<uint64_t, STAR_NTOS_ADDRESS_SPACES>* previousObs,
    uint64_t preferredActive,
    uint64_t& outCr3,
    uint32_t& outSize,
    bool& outDynamicOk) const {
    std::vector<uint64_t> candidates;
    candidates.reserve(1 + STAR_NTOS_ADDRESS_SPACES + extraCandidates.size());

    auto pushUnique = [&](uint64_t v) {
        if (v == 0) return;
        if (std::find(candidates.begin(), candidates.end(), v) == candidates.end()) {
            candidates.push_back(v);
        }
    };

    for (uint32_t i = 0; i < STAR_NTOS_ADDRESS_SPACES; ++i) {
        pushUnique(proc.observed_cr3[i]);
    }
    for (uint64_t ex : extraCandidates) {
        pushUnique(ex);
    }
    pushUnique(proc.cr3);

    auto wasPreviouslySeen = [&](uint64_t c) -> bool {
        if (!previousObs) return false;
        for (uint64_t prev : *previousObs) {
            if (prev == c && c != 0) return true;
        }
        return false;
    };

    bool found = false;
    int bestTotalScore = -1;
    uint64_t bestCand = 0;
    uint32_t bestSize = 0;
    bool bestDyn = false;

    for (uint64_t cand : candidates) {
        CandidateScore sc = scoreCandidateCr3(cand, proc.base_address, proc.cr3);
        if (!sc.peOk) continue;

        int total = sc.score;
        // 本轮追踪窗口刚新发现的非静态影子 CR3，优先于历史残留的旧影子 CR3
        if (previousObs && cand != proc.cr3 && !wasPreviouslySeen(cand)) {
            total += 10;
        }
        // 分数完全相同时保持当前已绑定根，避免无意义切换抖动
        if (preferredActive != 0 && cand == preferredActive) {
            total += 1;
        }

        if (!found || total > bestTotalScore) {
            found = true;
            bestTotalScore = total;
            bestCand = cand;
            bestSize = sc.imageSize;
            bestDyn = sc.dynamicOk;
        }
    }

    if (found) {
        outCr3 = bestCand;
        outSize = bestSize;
        outDynamicOk = bestDyn;
    }
    return found;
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

    // 附着时主动开启一次硬件 CR3 追踪窗口（即使 observed_cr3 已有历史缓存也不盲从旧值）
    if (enableTrackFallback) {
        {
            std::lock_guard<std::mutex> lk(mutex_);
            info_.pid = proc.pid;
            info_.baseAddress = proc.base_address;
            info_.ntosLayout = proc.layout;
            info_.imageName = processName;
            info_.staticCr3 = proc.cr3;
            info_.imageSize = proc.image_size;
            info_.matchSource = proc.source;
            info_.observedCr3 = {};
            info_.activeCr3 = 0;
        }
        if (captureShadowCr3(16, 150)) {
            return true;
        }
    }

    uint64_t bestCr3 = 0;
    uint32_t peSize = proc.image_size;
    bool dynOk = false;
    bool ok = selectBestFromCandidates(proc, {}, nullptr, 0, bestCr3, peSize, dynOk);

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
        ? (diag_.usingShadowCr3 ? "已锁定影子 CR3 并通过 PE+动态页验真" : "已锁定标准 CR3 并通过 PE 验真")
        : "PE 验真失败（目标可能处于保护态或刚启动）";
    return ok;
}

bool Cr3Resolver::captureShadowCr3(uint64_t maxTrackedProcesses, uint32_t waitMs) {
    std::lock_guard<std::mutex> trkLock(trackMutex_);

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

    // 同时采集 StarNtosDump 中该进程的 address_spaces[4] 作为补充候选池
    std::vector<uint64_t> extra;
    {
        auto dump = std::make_unique<StarNtosDump>();
        if (star_ntos_dump(dump.get()) == STAR_STATUS_OK &&
            star_validate_header(&dump->header, STAR_MAGIC_NTOS_DUMP, sizeof(*dump)) == 0) {
            for (uint32_t i = 0; i < STAR_NTOS_MAX_PROCESSES; ++i) {
                const auto& p = dump->processes[i];
                if (p.id == snapshot.pid || p.base_address == snapshot.baseAddress) {
                    for (uint32_t k = 0; k < STAR_NTOS_ADDRESS_SPACES; ++k) {
                        if (p.address_spaces[k] != 0) extra.push_back(p.address_spaces[k]);
                    }
                }
            }
        }
    }

    uint64_t bestCr3 = 0;
    uint32_t peSize = refreshed.image_size;
    bool dynOk = false;
    const bool hasBeforeObs =
        std::any_of(snapshot.observedCr3.begin(), snapshot.observedCr3.end(),
                    [](uint64_t v) { return v != 0; });
    bool ok = selectBestFromCandidates(
        refreshed, extra,
        hasBeforeObs ? &snapshot.observedCr3 : nullptr,
        snapshot.activeCr3,
        bestCr3, peSize, dynOk);

    std::lock_guard<std::mutex> lk(mutex_);
    info_.staticCr3 = refreshed.cr3;
    for (uint32_t i = 0; i < STAR_NTOS_ADDRESS_SPACES; ++i) {
        info_.observedCr3[i] = refreshed.observed_cr3[i];
    }
    if (ok) {
        if (info_.activeCr3 != 0 && info_.activeCr3 != bestCr3) diag_.rotationCount++;
        info_.activeCr3 = bestCr3;
        info_.imageSize = peSize;
    }
    diag_.activeCr3 = info_.activeCr3;
    diag_.staticCr3 = info_.staticCr3;
    diag_.observedCr3 = info_.observedCr3;
    diag_.usingShadowCr3 = (info_.activeCr3 != 0 && info_.activeCr3 != info_.staticCr3);
    diag_.lastEvent = ok
        ? (diag_.usingShadowCr3 ? "硬件追踪窗口锁定有效影子 CR3" : "硬件追踪窗口锁定标准 CR3")
        : "追踪窗口未发现可用 CR3";
    return ok;
}

bool Cr3Resolver::revalidateOrRotate(bool forceTrackRefresh,
                                     bool requireDynamicOrigin,
                                     uint32_t trackWaitMs) {
    TargetProcessInfo snap;
    {
        std::lock_guard<std::mutex> lk(mutex_);
        snap = info_;
    }
    if (snap.pid == 0 || snap.baseAddress == 0) return false;

    if (!forceTrackRefresh) {
        CandidateScore cur = scoreCandidateCr3(snap.activeCr3, snap.baseAddress, snap.staticCr3);
        const bool isStaticAlias = (snap.staticCr3 != 0 && snap.activeCr3 == snap.staticCr3);
        if (cur.peOk && !isStaticAlias && (!requireDynamicOrigin || cur.dynamicOk)) {
            return true;
        }
    }

    // 优先通过短时硬件追踪窗口捕获最新轮换根，捕获失败时再按 PID 候选项降级重选
    if (captureShadowCr3(16, trackWaitMs)) {
        return true;
    }

    StarNtosFoundProcess proc{};
    if (star_ntos_find_by_pid(snap.pid, 0, &proc) == STAR_STATUS_OK && proc.found) {
        uint64_t nextCr3 = 0;
        uint32_t sz = 0;
        bool dynOk = false;
        if (selectBestFromCandidates(proc, {}, &snap.observedCr3, snap.activeCr3, nextCr3, sz, dynOk)) {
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
            diag_.lastEvent = "检测到根失效或诱饵静态根，已热切换到高分 CR3";
            return true;
        }
    }

    return false;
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
