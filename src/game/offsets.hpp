#pragma once

#include <cstdint>
#include <mutex>
#include <string>

namespace star::game {

/**
 * @brief 游戏内存偏移表（默认值为 2026-12-22 离线版实测值）
 *
 * 支持运行期从 offsets.json 热加载覆盖，也可由 Dumper 模块自动更新写回。
 */
struct OffsetTable {
    // ---- 全局 RVA（相对 r5apex_dx12.exe 基址）----
    uint64_t localPlayer = 0x3eae768;  ///< 本地玩家指针
    uint64_t entityList  = 0x6b53758;  ///< 实体列表首地址（0x4000 槽，步长 0x20）
    uint64_t viewRender  = 0x5269e40;  ///< CViewRender 全局指针
    uint64_t viewMatrix  = 0x11a390;   ///< CViewRender 内部矩阵指针偏移
    uint64_t levelName   = 0x3f02f82;  ///< 地图名 ASCII 缓冲

    // ---- 实体列表扫描参数 ----
    uint32_t entitySlots  = 0x4000;
    uint32_t entityStride = 0x20;

    // ---- 实体结构体字段偏移 ----
    uint64_t entModelNamePtr  = 0x30;   ///< 模型路径字符串指针 (.rmdl)
    uint64_t entVecVelocity   = 0x160;  ///< m_vecAbsVelocity (Vec3)
    uint64_t entOriginPtr     = 0x170;  ///< 世界原点指针（须解引用得 Vec3）
    uint64_t entShieldHealth  = 0x18c;  ///< m_shieldHealth (int32)
    uint64_t entShieldMax     = 0x190;  ///< m_shieldHealthMax (int32)
    uint64_t entHealth        = 0x330;  ///< m_iHealth (int32)
    uint64_t entTeam          = 0x340;  ///< m_iTeamNum (int32)
    uint64_t entSignifierPtr  = 0x478;  ///< m_iSignifierName 指针 ("player"/"npc_dummie")
    uint64_t entLifeState       = 0x698;  ///< m_lifeState (uint8, 0=存活)
    uint64_t entBoneMaxComputed = 0xde0;  ///< 骨骼实时计算上限索引 (uint16_t, 见 GetBoneOrMatrix)
    uint64_t entBoneObj         = 0xde8;  ///< 骨骼对象指针（*boneObj -> BoneMatrix3x4[]）
    uint64_t entCStudioHdr    = 0xfd0;  ///< CStudioHdr 指针（*(cstudio + 0x08) -> studiohdr_t*）
    uint64_t cstudioShdrOff   = 0x08;   ///< CStudioHdr -> studiohdr_t*
};

/// 线程安全的全局偏移管理仓库
class OffsetStore {
public:
    static OffsetStore& instance();

    OffsetTable snapshot() const;
    void set(const OffsetTable& next);

    bool loadFromJson(const std::string& path = "offsets.json");
    bool saveToJson(const std::string& path = "offsets.json") const;

private:
    OffsetStore() = default;
    mutable std::mutex mutex_;
    OffsetTable table_{};
};

} // namespace star::game
