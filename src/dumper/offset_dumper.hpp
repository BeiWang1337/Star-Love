#pragma once

#include "core/memory.hpp"
#include "core/process_watcher.hpp"
#include "game/offsets.hpp"
#include "game/studio_hdr.hpp"
#include <cstdint>
#include <string>
#include <vector>

namespace star::dumper {

/// 单个导出项（供日志展示与报告生成）
struct DumpedEntry {
    std::string name;
    uint64_t value = 0;
    bool     verified = false;
    std::string source;
};

/// 完整 Dump 报告
struct OffsetDumpReport {
    bool success = false;
    uint32_t timeDateStamp = 0;
    uint32_t sizeOfImage = 0;
    game::OffsetTable table{};
    std::vector<DumpedEntry> entries;
    std::vector<game::StudioModelSummary> models;
    double elapsedMs = 0.0;
    std::string summaryMessage;
};

/**
 * @brief 自动化偏移与 NetVar Dumper
 *
 * 通过 Star-HV 远程读取运行中 r5apex_dx12.exe 的 .text / .rdata / .data 节区：
 *   1. 利用特征码提取全局核心指针（LOCAL_PLAYER, ENTITY_LIST, VIEW_RENDER, LEVEL_NAME）；
 *   2. 定位 .rdata 中的 NetVar 属性名并扫描 .data 表项与 .text 初始化器提取字段偏移；
 *   3. 扫描当前存活实体关联的 studiohdr_t 导出全量骨骼名称字典；
 *   4. 生成 dumped_offsets.hpp、offsets.json 与 studio_bones.json。
 */
class OffsetDumper {
public:
    static OffsetDumpReport run(core::MemoryAccessor& mem,
                                const core::ModulePeInfo& pe,
                                bool dumpLiveModels = true);

    static bool exportCppHeader(const OffsetDumpReport& report,
                                const std::string& path = "dumped_offsets.hpp");

    static bool exportModelsJson(const OffsetDumpReport& report,
                                 const std::string& path = "studio_bones.json");
};

} // namespace star::dumper
