#include "game/entity_scanner.hpp"
#include "api.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace star::game {

EntityScanner::EntityScanner(core::MemoryAccessor& mem,
                             StudioHdrCache& studioCache,
                             MatrixEstimator& matrixEst)
    : mem_(mem), studioCache_(studioCache), matrixEst_(matrixEst) {}

void EntityScanner::reset() {
    roster_.clear();
    cachedMatrixPtr_.store(0, std::memory_order_release);
    cachedSvGravity_ = kDefaultSvGravity;
    cachedWepPtr_ = 0;
    cachedMenuIconPtr_ = 0;
    cachedWepModelPtr_ = 0;
    cachedMenuIcon_.clear();
    cachedWepModel_.clear();
    lastLevelName_.clear();
    lastRosterRebuild_ = {};
    matrixEst_.reset();
    studioCache_.clear();
}

void EntityScanner::readLocalState(uint64_t gameBase,
                                   uint64_t localEnt,
                                   const OffsetTable& off,
                                   LocalPlayerState& outLocal) {
    uint64_t localVt = 0;
    uint64_t localOriginPtr = 0;
    uint32_t activeWepHandle = 0xFFFFFFFFu;
    Vec3 camOrg{};
    Vec3 viewAng{};

    // 周期刷新 sv_gravity ConVar（默认 750.0f）
    uint64_t svGravCvarPtr = 0;
    const bool checkGravity = (sequence_ % 120ULL) == 1ULL;

    std::vector<StarBatchReadItem> items;
    items.reserve(10);
    auto push = [&](uint64_t addr, void* dst, uint32_t len) {
        if (!core::isValidUserPtr(addr, len)) return;
        StarBatchReadItem it{};
        it.address = addr;
        it.buffer = reinterpret_cast<uint64_t>(dst);
        it.length = len;
        items.push_back(it);
    };

    push(localEnt, &localVt, 8);
    push(localEnt + off.entOriginPtr, &localOriginPtr, 8);
    push(localEnt + off.entHealth, &outLocal.health, 4);
    push(localEnt + off.entShieldHealth, &outLocal.shield, 4);
    push(localEnt + off.entShieldMax, &outLocal.shieldMax, 4);
    push(localEnt + off.entTeam, &outLocal.team, 4);
    push(localEnt + off.entVecVelocity, &outLocal.velocity, sizeof(Vec3));
    if (off.playerCameraOrigin != 0) push(localEnt + off.playerCameraOrigin, &camOrg, sizeof(Vec3));
    if (off.playerViewAngles != 0) push(localEnt + off.playerViewAngles, &viewAng, sizeof(Vec3));
    if (off.playerLatestWeapons != 0) push(localEnt + off.playerLatestWeapons, &activeWepHandle, 4);
    if (checkGravity && off.svGravityPtr != 0) push(gameBase + off.svGravityPtr, &svGravCvarPtr, 8);
    mem_.readBatch(items);

    if (checkGravity && core::isValidUserPtr(svGravCvarPtr, 0x80)) {
        float gVal = 0.0f;
        if (mem_.read(svGravCvarPtr + 0x58, gVal) && gVal > 100.0f && gVal < 3000.0f) {
            cachedSvGravity_ = gVal;
        }
    }

    bool localOriginOk = false;
    if (core::isValidUserPtr(localOriginPtr, 12)) {
        localOriginOk = mem_.read(localOriginPtr, outLocal.position);
    }
    const bool localPosNonZero =
        std::fabs(outLocal.position.x) > 1e-3f ||
        std::fabs(outLocal.position.y) > 1e-3f ||
        std::fabs(outLocal.position.z) > 1e-3f;
    outLocal.ptr = localEnt;
    outLocal.vtable = localVt;
    if (!outLocal.velocity.isFinite()) outLocal.velocity = Vec3{};
    outLocal.valid = localOriginOk && outLocal.position.isFinite() &&
                     localPosNonZero && outLocal.team > 0;

    if (camOrg.isFinite() &&
        (std::fabs(camOrg.x) > 1e-2f || std::fabs(camOrg.y) > 1e-2f || std::fabs(camOrg.z) > 1e-2f)) {
        outLocal.cameraOrigin = camOrg;
    } else if (outLocal.valid) {
        outLocal.cameraOrigin = outLocal.position + Vec3{0.0f, 0.0f, 64.0f};
    }
    if (viewAng.isFinite()) {
        outLocal.viewAngles = viewAng;
    }

    // 读取当前手持武器 / 投掷物 (m_latestPrimaryWeapons[0] -> CWeaponX)
    const uint32_t wepSlot = activeWepHandle & 0xFFFFu;
    if (activeWepHandle == 0xFFFFFFFFu || wepSlot >= off.entitySlots || off.weaponSettingsBase == 0) {
        return;
    }

    uint64_t wepPtr = 0;
    if (!mem_.read(gameBase + off.entityList + static_cast<uint64_t>(wepSlot) * off.entityStride, wepPtr) ||
        !core::isValidUserPtr(wepPtr, 0x3000)) {
        return;
    }

    const uint64_t wsBase = wepPtr + off.weaponSettingsBase;
    uint64_t wepModelPtr = 0;
    uint64_t menuIconPtr = 0;
    float inhOwner = 0.0f, inhBase = 0.0f, spd = 0.0f, pitchOff = 0.0f, gravScale = 1.0f, fuse = 0.0f;
    uint8_t isMelee = 0;
    Vec3 viewOff{};

    items.clear();
    items.reserve(10);
    push(wepPtr + off.entModelNamePtr, &wepModelPtr, 8);
    push(wsBase + off.weaponSettingMenuIcon, &menuIconPtr, 8);
    push(wsBase + off.weaponSettingInheritOwner, &inhOwner, 4);
    push(wsBase + off.weaponSettingInheritBase, &inhBase, 4);
    push(wsBase + off.weaponSettingLaunchSpeed, &spd, 4);
    push(wsBase + off.weaponSettingPitchOffset, &pitchOff, 4);
    push(wsBase + off.weaponSettingGravityScale, &gravScale, 4);
    push(wsBase + off.weaponSettingIsMelee, &isMelee, 1);
    push(wsBase + off.weaponSettingGrenadeOff, &viewOff, sizeof(Vec3));
    push(wsBase + off.weaponSettingFuseTime, &fuse, 4);
    mem_.readBatch(items);

    if (wepPtr != cachedWepPtr_ || menuIconPtr != cachedMenuIconPtr_ || wepModelPtr != cachedWepModelPtr_) {
        cachedWepPtr_ = wepPtr;
        cachedMenuIconPtr_ = menuIconPtr;
        cachedWepModelPtr_ = wepModelPtr;

        char iconBuf[128] = {};
        char mdlBuf[160] = {};
        items.clear();
        if (core::isValidUserPtr(menuIconPtr, 4)) push(menuIconPtr, iconBuf, sizeof(iconBuf) - 1);
        if (core::isValidUserPtr(wepModelPtr, 4)) push(wepModelPtr, mdlBuf, sizeof(mdlBuf) - 1);
        if (!items.empty()) mem_.readBatch(items);
        iconBuf[sizeof(iconBuf) - 1] = '\0';
        mdlBuf[sizeof(mdlBuf) - 1] = '\0';
        cachedMenuIcon_ = iconBuf;
        cachedWepModel_ = mdlBuf;
    }

    auto& wb = outLocal.weapon;
    wb.valid             = true;
    wb.weaponPtr         = wepPtr;
    wb.svGravity         = cachedSvGravity_;
    wb.projectileSpeed   = (std::isfinite(spd) && spd >= 0.0f && spd < 200000.0f) ? spd : 0.0f;
    wb.launchPitchOffset = (std::isfinite(pitchOff) && std::fabs(pitchOff) < 89.0f) ? pitchOff : 0.0f;
    wb.gravityScale      = (std::isfinite(gravScale) && gravScale >= 0.0f && gravScale < 20.0f) ? gravScale : 1.0f;
    wb.inheritOwnerVel   = (std::isfinite(inhOwner) && inhOwner >= 0.0f && inhOwner < 10.0f) ? inhOwner : 0.0f;
    wb.inheritBaseVel    = (std::isfinite(inhBase) && inhBase >= 0.0f && inhBase < 10.0f) ? inhBase : 0.0f;
    wb.fuseTime          = (std::isfinite(fuse) && fuse >= 0.0f && fuse < 30.0f) ? fuse : 0.0f;
    wb.viewLaunchOffset  = viewOff.isFinite() ? viewOff : Vec3{};
    wb.isMelee           = (isMelee != 0);
    wb.menuIcon          = cachedMenuIcon_;
    wb.grenadeKind       = classifyGrenade(wb.menuIcon, cachedWepModel_);
    wb.displayName       = formatWeaponDisplayName(wb.menuIcon, cachedWepModel_, wb.grenadeKind);
}

bool EntityScanner::readViewMatrix(uint64_t gameBase, const OffsetTable& off, Matrix4x4& outMat) {
    // 优先使用缓存的 ViewMatrix 指针（1 次 VMMCALL，原子无锁读写）
    uint64_t cachedPtr = cachedMatrixPtr_.load(std::memory_order_acquire);
    if (core::isValidUserPtr(cachedPtr, 64)) {
        if (mem_.readExact(cachedPtr, outMat.m.data(), 64) == 64) {
            outMat.valid = true;
            if (outMat.isFinite()) return true;
        }
        cachedMatrixPtr_.compare_exchange_strong(cachedPtr, 0, std::memory_order_acq_rel);
    }

    // 缓存失效时用 3 跳指针链重新解析: *( *(base + VIEW_RENDER) + VIEW_MATRIX )
    const int64_t ptrChain[] = {
        static_cast<int64_t>(off.viewRender),
        static_cast<int64_t>(off.viewMatrix)
    };
    uint64_t matPtr = 0;
    if (!mem_.readChain(gameBase, ptrChain, 2, &matPtr, sizeof(matPtr))) {
        return false;
    }
    if (!core::isValidUserPtr(matPtr, 64)) return false;

    if (mem_.readExact(matPtr, outMat.m.data(), 64) != 64) return false;
    outMat.valid = true;
    if (!outMat.isFinite()) return false;

    cachedMatrixPtr_.store(matPtr, std::memory_order_release);
    return true;
}

void EntityScanner::refreshViewMatrixFast(uint64_t gameBase) {
    if (gameBase == 0) return;
    OffsetTable off = OffsetStore::instance().snapshot();
    Matrix4x4 mat{};
    if (readViewMatrix(gameBase, off, mat)) {
        matrixEst_.publish(mat, std::chrono::steady_clock::now(), true);
    }
}

bool EntityScanner::fetchLatestViewMatrix(uint64_t gameBase, Matrix4x4& outMat) {
    if (gameBase == 0) return false;
    OffsetTable off = OffsetStore::instance().snapshot();
    return readViewMatrix(gameBase, off, outMat);
}

bool EntityScanner::rebuildRoster(uint64_t gameBase,
                                  const OffsetTable& off,
                                  uint64_t localEnt,
                                  uint64_t localVt,
                                  bool includeDummies) {
    roster_.clear();
    const size_t listBytes = static_cast<size_t>(off.entitySlots) * off.entityStride;
    if (listBytes == 0) return false;

    std::vector<uint8_t> rawList(listBytes, 0);
    star_touch_writable(rawList.data(), rawList.size());
    if (mem_.readExact(gameBase + off.entityList, rawList.data(), rawList.size()) < listBytes) {
        return false;
    }

    struct RawCand { int slot; uint64_t ent; };
    std::vector<RawCand> cands;
    cands.reserve(512);
    for (uint32_t i = 0; i < off.entitySlots; ++i) {
        uint64_t ptr = 0;
        std::memcpy(&ptr, rawList.data() + static_cast<size_t>(i) * off.entityStride, 8);
        if (core::isValidUserPtr(ptr, 0x1000)) {
            cands.push_back({static_cast<int>(i), ptr});
        }
    }
    lastNonNullSlots_ = cands.size();
    if (cands.empty()) return true;

    // 批读第 1 轮：实体类型、模型指针、原点指针、血量、队伍、状态、骨骼对象、studiohdr
    struct R1 {
        uint64_t vtable;
        uint64_t modelPtr;
        uint64_t originPtr;
        int32_t  health;
        int32_t  team;
        uint64_t sigPtr;
        uint8_t  lifeState;
        uint64_t boneObj;
        uint64_t cstudio;
    };
    std::vector<R1> r1(cands.size());
    star_touch_writable(r1.data(), r1.size() * sizeof(R1));
    std::vector<StarBatchReadItem> items;
    items.reserve(cands.size() * 9);

    for (size_t i = 0; i < cands.size(); ++i) {
        uint64_t e = cands[i].ent;
        auto push = [&](uint64_t fieldOff, void* dst, uint32_t len) {
            StarBatchReadItem it{};
            it.address = e + fieldOff;
            it.buffer = reinterpret_cast<uint64_t>(dst);
            it.length = len;
            items.push_back(it);
        };
        push(0x00,                &r1[i].vtable,    8);
        push(off.entModelNamePtr, &r1[i].modelPtr,  8);
        push(off.entOriginPtr,    &r1[i].originPtr, 8);
        push(off.entHealth,       &r1[i].health,    4);
        push(off.entTeam,         &r1[i].team,      4);
        push(off.entSignifierPtr, &r1[i].sigPtr,    8);
        push(off.entLifeState,    &r1[i].lifeState, 1);
        push(off.entBoneObj,      &r1[i].boneObj,   8);
        push(off.entCStudioHdr,   &r1[i].cstudio,   8);
    }
    if (!mem_.readBatch(items)) return false;

    // 预筛可能是玩家或靶场假人的实体
    struct Stage2 {
        int slot = 0;
        uint64_t ent = 0;
        R1 d{};
        char sig[32]{};
        char mdl[96]{};
        uint64_t shdr = 0;
        bool isLocal = false;
    };
    std::vector<Stage2> s2;
    s2.reserve(96);
    for (size_t i = 0; i < cands.size(); ++i) {
        const auto& d = r1[i];
        bool isLoc = (cands[i].ent == localEnt);
        if (!isLoc) {
            if (d.health <= 0 || d.health > 1000) continue;
            if (d.team <= 0 || d.team > 200) continue;
        }
        bool sameVt = (localVt != 0 && d.vtable == localVt);
        if (!sameVt && !includeDummies) continue;
        if (!core::isValidUserPtr(d.originPtr, 12) || !core::isValidUserPtr(d.boneObj, 8)) continue;

        Stage2 item{};
        item.slot = cands[i].slot;
        item.ent = cands[i].ent;
        item.d = d;
        item.isLocal = isLoc;
        s2.push_back(item);
    }
    if (s2.empty()) return true;

    // 批读第 2 轮：解引用 signifier、modelName、studiohdr_t*
    items.clear();
    for (auto& s : s2) {
        auto push = [&](uint64_t addr, void* dst, uint32_t len) {
            if (!core::isValidUserPtr(addr, len)) return;
            StarBatchReadItem it{};
            it.address = addr;
            it.buffer = reinterpret_cast<uint64_t>(dst);
            it.length = len;
            items.push_back(it);
        };
        push(s.d.sigPtr, s.sig, sizeof(s.sig) - 1);
        push(s.d.modelPtr, s.mdl, sizeof(s.mdl) - 1);
        if (core::isValidUserPtr(s.d.cstudio, 16)) {
            push(s.d.cstudio + off.cstudioShdrOff, &s.shdr, 8);
        }
    }
    mem_.readBatch(items);

    for (const auto& s : s2) {
        bool isPlayer = (localVt != 0 && s.d.vtable == localVt) || (std::strcmp(s.sig, "player") == 0);
        bool isDummy = (std::strcmp(s.sig, "npc_dummie") == 0);
        if (!isPlayer && !(includeDummies && isDummy)) continue;

        RosterSlot slot{};
        slot.slot = s.slot;
        slot.ent = s.ent;
        slot.vtable = s.d.vtable;
        slot.originPtr = s.d.originPtr;
        slot.boneObj = s.d.boneObj;
        slot.shdr = s.shdr;
        slot.team = s.d.team;
        slot.isLocal = s.isLocal;
        slot.isDummy = isDummy;
        slot.signifier = s.sig;
        slot.modelName = s.mdl;
        roster_.push_back(std::move(slot));
    }

    return true;
}

std::shared_ptr<const WorldSnapshot> EntityScanner::scanTick(uint64_t gameBase,
                                                             bool includeDummies,
                                                             bool includeTeammates,
                                                             bool useDynamicBones) {
    auto t0 = std::chrono::steady_clock::now();
    OffsetTable off = OffsetStore::instance().snapshot();

    auto snap = std::make_shared<WorldSnapshot>();
    snap->sequence = ++sequence_;
    snap->captureTime = t0;

    if (gameBase == 0) return snap;

    // ---- 阶段 A：读取地图名、LocalPlayer 指针、视角矩阵 ----
    char levelBuf[48] = {};
    mem_.readExact(gameBase + off.levelName, levelBuf, sizeof(levelBuf) - 1);
    snap->levelName = levelBuf;
    snap->inGame = (!snap->levelName.empty() &&
                    snap->levelName != "mp_lobby" &&
                    snap->levelName != "nomap");

    Matrix4x4 vm{};
    if (readViewMatrix(gameBase, off, vm)) {
        matrixEst_.publish(vm, std::chrono::steady_clock::now(), false);
        snap->viewMatrix = vm;
    }

    uint64_t localEnt = 0;
    mem_.read(gameBase + off.localPlayer, localEnt);

    if (snap->levelName != lastLevelName_) {
        lastLevelName_ = snap->levelName;
        roster_.clear();
        cachedMatrixPtr_.store(0, std::memory_order_release);
    } else if ((sequence_ % 240ULL) == 0) {
        // 每 ~1s 使缓存指针重置一次并通过 3 跳链核对最新地址，防止切换视频比例/分辨率后旧指针残留
        cachedMatrixPtr_.store(0, std::memory_order_release);
    }

    if (!core::isValidUserPtr(localEnt, 0x1000)) {
        snap->scanMs = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - t0).count();
        return snap;
    }

    // 读取本地玩家状态、相机视角与当前武器弹道参数
    readLocalState(gameBase, localEnt, off, snap->local);
    const uint64_t localVt = snap->local.vtable;

    if (!snap->inGame) {
        snap->scanMs = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - t0).count();
        return snap;
    }

    // ---- 周期重建名册（每 500ms 或空表时）----
    auto now = std::chrono::steady_clock::now();
    if (roster_.empty() || (now - lastRosterRebuild_) >= std::chrono::milliseconds(500)) {
        rebuildRoster(gameBase, off, localEnt, localVt, includeDummies);
        lastRosterRebuild_ = now;
    }
    snap->nonNullSlots = lastNonNullSlots_;

    if (roster_.empty()) {
        snap->scanMs = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - t0).count();
        return snap;
    }

    // ---- 阶段 B 第 1 轮：批读名册中实体的实时属性、*originPtr、*boneObj 与 maxComputedBone ----
    struct LiveFields {
        int32_t  health = 0;
        int32_t  shield = 0;
        int32_t  shieldMax = 0;
        int32_t  team = 0;
        int32_t  bleedoutState = 0;
        uint8_t  lifeState = 0;
        uint16_t maxComputedBone = 0;
        Vec3     velocity{};
        Vec3     origin{};
        uint64_t boneArr = 0;
        uint64_t originPtrNow = 0;
        uint64_t boneObjNow = 0;
    };
    std::vector<LiveFields> live(roster_.size());
    star_touch_writable(live.data(), live.size() * sizeof(LiveFields));

    std::vector<StarBatchReadItem> items;
    items.reserve(roster_.size() * 12);
    for (size_t i = 0; i < roster_.size(); ++i) {
        const auto& r = roster_[i];
        auto push = [&](uint64_t addr, void* dst, uint32_t len) {
            if (!core::isValidUserPtr(addr, len)) return;
            StarBatchReadItem it{};
            it.address = addr;
            it.buffer = reinterpret_cast<uint64_t>(dst);
            it.length = len;
            items.push_back(it);
        };
        push(r.ent + off.entHealth,       &live[i].health,      4);
        push(r.ent + off.entShieldHealth, &live[i].shield,      4);
        push(r.ent + off.entShieldMax,    &live[i].shieldMax,   4);
        push(r.ent + off.entTeam,         &live[i].team,        4);
        push(r.ent + off.entLifeState,    &live[i].lifeState,   1);
        if (off.entBleedoutState != 0 && !r.isDummy) {
            push(r.ent + off.entBleedoutState, &live[i].bleedoutState, 4);
        }
        if (off.entBoneMaxComputed != 0) {
            push(r.ent + off.entBoneMaxComputed, &live[i].maxComputedBone, sizeof(uint16_t));
        }
        push(r.ent + off.entVecVelocity,  &live[i].velocity,    sizeof(Vec3));
        push(r.ent + off.entOriginPtr,    &live[i].originPtrNow,8);
        push(r.ent + off.entBoneObj,      &live[i].boneObjNow,  8);
        push(r.originPtr,                 &live[i].origin,      sizeof(Vec3));
        push(r.boneObj,                   &live[i].boneArr,     8);
    }
    mem_.readBatch(items);

    // 解析目标骨骼映射并分配连续骨骼矩阵读取池
    struct TargetBoneJob {
        size_t rosterIdx;
        ResolvedBoneMap map;
        size_t poolOffset;
        size_t sliceBytes;
    };
    std::vector<TargetBoneJob> jobs;
    jobs.reserve(roster_.size());
    size_t totalBoneBytes = 0;

    for (size_t i = 0; i < roster_.size(); ++i) {
        auto& r = roster_[i];
        const auto& lf = live[i];
        if (core::isValidUserPtr(lf.originPtrNow, 12)) r.originPtr = lf.originPtrNow;
        if (core::isValidUserPtr(lf.boneObjNow, 8)) r.boneObj = lf.boneObjNow;
        if (!includeDummies && r.isDummy) continue;
        if (r.isLocal) continue; // ESP/自瞄列表默认不收录自己
        if (lf.lifeState != 0 || lf.health <= 0 || lf.health > 1000) continue;
        if (!includeTeammates && snap->local.valid && lf.team == snap->local.team) continue;
        if (!lf.origin.isFinite() || !core::isValidUserPtr(lf.boneArr, 0x30)) continue;

        ResolvedBoneMap bmap{};
        if (useDynamicBones && core::isValidUserPtr(r.shdr, 0x100)) {
            bmap = studioCache_.resolve(mem_, r.shdr);
        } else {
            bmap.bones = kUcReferenceBones;
            bmap.maxBoneIndex = 46;
        }
        bmap.maxBoneIndex = std::clamp(bmap.maxBoneIndex, 0, 511);
        size_t bytes = static_cast<size_t>(bmap.maxBoneIndex + 1) * sizeof(BoneMatrix3x4);
        jobs.push_back({i, bmap, totalBoneBytes, bytes});
        totalBoneBytes += bytes;
    }

    // ---- 阶段 B 第 2 轮：一次批读全部目标的连续骨骼数组切片 ----
    std::vector<uint8_t> bonePool(totalBoneBytes, 0);
    if (!jobs.empty()) {
        star_touch_writable(bonePool.data(), bonePool.size());
        items.clear();
        items.reserve(jobs.size());
        for (const auto& jb : jobs) {
            StarBatchReadItem it{};
            it.address = live[jb.rosterIdx].boneArr;
            it.buffer = reinterpret_cast<uint64_t>(bonePool.data() + jb.poolOffset);
            it.length = static_cast<uint32_t>(jb.sliceBytes);
            items.push_back(it);
        }
        mem_.readBatch(items);

        snap->entities.reserve(jobs.size());
        for (size_t k = 0; k < jobs.size(); ++k) {
            const auto& jb = jobs[k];
            const auto& r = roster_[jb.rosterIdx];
            const auto& lf = live[jb.rosterIdx];

            EntityState es{};
            es.id = r.slot + 1;
            es.ptr = r.ent;
            es.vtableRva = (r.vtable >= gameBase) ? (r.vtable - gameBase) : 0;
            es.studioHdr = r.shdr;
            es.valid = true;
            es.isLocal = r.isLocal;
            es.isDummy = r.isDummy;
            es.position = lf.origin;
            es.velocity = lf.velocity.isFinite() ? lf.velocity : Vec3{};
            es.health = lf.health;
            es.shield = lf.shield;
            es.shieldMax = lf.shieldMax;
            es.team = lf.team;
            es.lifeState = lf.lifeState;
            es.bleedoutState = (!r.isDummy && lf.bleedoutState > 0 && lf.bleedoutState < 16)
                                   ? lf.bleedoutState
                                   : 0;
            es.signifier = r.signifier;
            es.modelName = r.modelName;
            es.boneMap = jb.map;

            if (items[k].status == STAR_STATUS_OK && items[k].bytes >= jb.sliceBytes) {
                const auto* mats = reinterpret_cast<const BoneMatrix3x4*>(
                    bonePool.data() + jb.poolOffset);

                // 读取引擎实时计算骨骼上界 ent + 0xDE0 (Dummy=32, Revenant=41)，高于此索引的尾部骨骼未参与 SetupBones 实时写入
                const uint16_t computedLimit =
                    (off.entBoneMaxComputed != 0 && lf.maxComputedBone > 0 && lf.maxComputedBone < 512)
                    ? lf.maxComputedBone
                    : 0;
                const int numBonesLimit =
                    (jb.map.numBones > 0 && jb.map.numBones < 512)
                    ? static_cast<int>(jb.map.numBones)
                    : 512;

                // 1) 逐关节读取并做边界/计算上限/矩阵基向量/非零校验（彻底杜绝 Dummy >=33 脚掌滞留 bind pose 问题）
                std::array<Vec3, kJointCount> locals{};
                for (int j = 0; j < kJointCount; ++j) {
                    const int boneIdx = jb.map.bones[j];
                    if (boneIdx < 0 || boneIdx > jb.map.maxBoneIndex || boneIdx >= numBonesLimit) {
                        es.jointValid[j] = 0;
                        continue;
                    }
                    if (computedLimit > 0 && boneIdx > static_cast<int>(computedLimit)) {
                        es.jointValid[j] = 0;
                        continue;
                    }
                    const auto& bm = mats[boneIdx];
                    const Vec3 lj = bm.translation();
                    const float rotNormSq = bm.m[0] * bm.m[0] + bm.m[1] * bm.m[1] + bm.m[2] * bm.m[2];
                    const float posNormSq = lj.x * lj.x + lj.y * lj.y + lj.z * lj.z;
                    if (!lj.isFinite() || rotNormSq < 0.1f || posNormSq < 0.01f) {
                        es.jointValid[j] = 0;
                        continue;
                    }
                    locals[j] = lj;
                    es.joints[j] = lf.origin + lj;
                    es.jointValid[j] = 1;
                }

                // 2) 以骨盆/上胸为解剖学锚点剔除明显飞出或 LOD 停更的僵尸骨骼（例如 Dummy >=33 的脚趾）
                const bool hasAnchor = (es.jointValid[JOINT_PELVIS] != 0);
                const Vec3 anchor = hasAnchor ? locals[JOINT_PELVIS] : Vec3{0.0f, 0.0f, 35.0f};
                for (int j = 0; j < kJointCount; ++j) {
                    if (!es.jointValid[j]) continue;
                    if ((locals[j] - anchor).length() > 95.0f) {
                        es.jointValid[j] = 0;
                    }
                }

                auto validateFootBall = [&](int ankleSlot, int ballSlot) {
                    if (!es.jointValid[ballSlot]) return;
                    if (!es.jointValid[ankleSlot]) {
                        es.jointValid[ballSlot] = 0;
                        return;
                    }
                    const Vec3 delta = locals[ballSlot] - locals[ankleSlot];
                    const float dist = delta.length();
                    // 正常前掌距脚踝约 4~11u，若超过 16u 或明显高于脚踝说明是未随动作更新的旧缓冲
                    if (dist < 0.01f || dist > 16.0f || delta.z > 4.0f) {
                        es.jointValid[ballSlot] = 0;
                    }
                };
                validateFootBall(JOINT_L_ANKLE, JOINT_L_BALL);
                validateFootBall(JOINT_R_ANKLE, JOINT_R_BALL);

                // 3) 若关键躯干连线出现超长畸变段（如超过 42u），剔除异常端节点
                for (int l = 0; l < kUcLinkCount; ++l) {
                    int a = kSkeletonLinks[l][0];
                    int b = kSkeletonLinks[l][1];
                    if (es.jointValid[a] && es.jointValid[b]) {
                        if (es.joints[a].distanceTo(es.joints[b]) > 42.0f) {
                            // 优先保留靠近躯干中心的前驱节点
                            es.jointValid[b] = 0;
                        }
                    }
                }

                es.hasSkeleton = (es.jointValid[JOINT_HEAD] && es.jointValid[JOINT_CHEST_UPPER] && es.jointValid[JOINT_PELVIS]);
            }
            snap->entities.push_back(std::move(es));
        }
    }

    // 紧接着骨骼池再次刷取一次最新 ViewMatrix，缩小实体与相机视角之间的采样子帧差
    Matrix4x4 vmAfter{};
    if (readViewMatrix(gameBase, off, vmAfter)) {
        matrixEst_.publish(vmAfter, std::chrono::steady_clock::now(), true);
        snap->viewMatrix = vmAfter;
    }

    snap->cachedModels = studioCache_.cachedModelCount();
    snap->scanMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - t0).count();
    return snap;
}

} // namespace star::game
