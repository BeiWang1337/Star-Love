#pragma once

#include "core/memory.hpp"
#include "game/entity_types.hpp"
#include "game/matrix_estimator.hpp"
#include "game/offsets.hpp"
#include "game/studio_hdr.hpp"
#include "game/world_snapshot.hpp"
#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace star::game {

/**
 * @brief 多阶段 Star-HV 批量实体与骨骼扫描器
 *
 * 将原来的几十次独立 RPM 压缩为固定 3 轮 scatter-gather VMMCALL：
 *   - 阶段 A（局势）：LevelName、LocalPlayer、ViewMatrix（指针链直读）；
 *   - 成员名册重建（~250ms 周期或换图时）：全扫 0x4000 槽实体指针并筛选 player / npc_dummie；
 *   - 阶段 B（高频扫描）：批读名册实体的属性、origin 指针解引用、以及连续骨骼矩阵切片，
 *     结合 StudioHdrCache 完成世界坐标合成并发布 WorldSnapshot。
 */
class EntityScanner {
public:
    EntityScanner(core::MemoryAccessor& mem,
                  StudioHdrCache& studioCache,
                  MatrixEstimator& matrixEst);

    /// 执行一次完整扫描周期，返回新快照
    std::shared_ptr<const WorldSnapshot> scanTick(uint64_t gameBase,
                                                  bool includeDummies,
                                                  bool includeTeammates,
                                                  bool useDynamicBones);

    /// 高频轻量刷新：仅单次读 ViewMatrix 并喂入估计器（供渲染线程/自瞄线程补帧）
    void refreshViewMatrixFast(uint64_t gameBase);

    /// 无估计延迟直读当前最新 ViewMatrix（不扰动速度估计器，供 UI 零延迟投影）
    bool fetchLatestViewMatrix(uint64_t gameBase, Matrix4x4& outMat);

    /// 重置内部缓存（切换游戏进程或换图时调用）
    void reset();

private:
    struct RosterSlot {
        int slot = 0;
        uint64_t ent = 0;
        uint64_t vtable = 0;
        uint64_t originPtr = 0;
        uint64_t boneObj = 0;
        uint64_t shdr = 0;
        int team = 0;
        bool isLocal = false;
        bool isDummy = false;
        std::string signifier;
        std::string modelName;
    };

    bool rebuildRoster(uint64_t gameBase,
                       const OffsetTable& off,
                       uint64_t localEnt,
                       uint64_t localVt,
                       bool includeDummies);

    bool readViewMatrix(uint64_t gameBase, const OffsetTable& off, Matrix4x4& outMat);
    void readLocalState(uint64_t gameBase, uint64_t localEnt, const OffsetTable& off, LocalPlayerState& outLocal);

    core::MemoryAccessor& mem_;
    StudioHdrCache& studioCache_;
    MatrixEstimator& matrixEst_;

    uint64_t sequence_ = 0;
    std::atomic<uint64_t> cachedMatrixPtr_{0};
    float cachedSvGravity_ = kDefaultSvGravity;
    uint64_t cachedWepPtr_ = 0;
    uint64_t cachedMenuIconPtr_ = 0;
    uint64_t cachedWepModelPtr_ = 0;
    std::string cachedMenuIcon_;
    std::string cachedWepModel_;
    size_t lastNonNullSlots_ = 0;
    std::string lastLevelName_;
    std::chrono::steady_clock::time_point lastRosterRebuild_{};
    std::vector<RosterSlot> roster_;
};

} // namespace star::game
