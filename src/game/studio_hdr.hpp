#pragma once

#include "core/memory.hpp"
#include "game/entity_types.hpp"
#include <cstdint>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace star::game {

/// 从 studiohdr_t 解析出的完整骨骼条目（供 Dumper 导出分析）
struct StudioBoneEntry {
    uint16_t index = 0;
    std::string name;
};

/// 从 studiohdr_t 解析出的 Hitbox 条目
struct StudioHitboxEntry {
    uint16_t bone = 0;
    uint16_t group = 0;
    Vec3 bbMin{};
    Vec3 bbMax{};
};

/// 完整模型头解析结果
struct StudioModelSummary {
    uint64_t shdrAddress = 0;
    uint16_t numBones = 0;
    uint16_t numHitboxes = 0;
    ResolvedBoneMap boneMap{};
    std::vector<StudioBoneEntry> bones;
    std::vector<StudioHitboxEntry> hitboxes;
};

/**
 * @brief Packed studiohdr_t 动态骨骼解析器（按 shdr 指针缓存）
 *
 * 解决不同传奇（如 Revenant 与 Dummy）骨骼索引不一致的问题：
 *   - 同模型实例共享同一个不可变的 studiohdr_t 指针；
 *   - 按 shdr 地址缓存映射结果，每个模型全程仅读取一次 12 KiB；
 *   - 优先按 12 字节打包骨骼表（+0x74 numbones, +0x76 boneindex）匹配规范骨骼名，
 *     缺失项再由 HitboxSet（+0x34）补齐，保证 100% 跨模型兼容。
 */
class StudioHdrCache {
public:
    /// 获取或解析指定 shdr 地址的 20 关节索引映射（线程安全）
    ResolvedBoneMap resolve(core::MemoryAccessor& mem, uint64_t shdrAddr);

    /// 解析完整模型骨骼字典与 Hitbox 列表（供 Dumper 导出）
    bool inspectFull(core::MemoryAccessor& mem, uint64_t shdrAddr, StudioModelSummary& out);

    /// 清空缓存（切换对局或重新附着时调用）
    void clear();

    size_t cachedModelCount() const;

private:
    StudioModelSummary parseBuffer(uint64_t shdrAddr, const std::vector<uint8_t>& buf) const;

    mutable std::mutex mutex_;
    std::unordered_map<uint64_t, ResolvedBoneMap> cache_;
};

} // namespace star::game
