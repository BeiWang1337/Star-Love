#pragma once

#include "core/memory.hpp"
#include "core/process_watcher.hpp"
#include <cstdint>
#include <string>
#include <vector>

namespace star::dumper {

/// 单次 IDA 风格特征码定义
struct PatternSpec {
    std::string pattern;     ///< 例: "48 8D 15 ? ? ? ? 48 C1 E1 05"
    int dispOffset = 0;      ///< int32 位移在匹配串内的字节偏移
    int instrLength = 0;     ///< 指令总长度（用于 RIP-relative 基点计算）
    int64_t extraAdjust = 0; ///< 额外偏移修正（如单例结构体 +0x08）
};

/**
 * @brief 远程内存特征码与字符串扫描器
 *
 * 直接从目标进程已映射的节区（如 .text / .rdata）读取字节流，
 * 支持通配符 '?' / '??' 扫描与 RIP-relative RVA 自动解码。
 */
class PatternScanner {
public:
    /// 按特征码扫描缓冲，返回所有命中的相对节区偏移
    static std::vector<size_t> findAllInBuffer(const std::vector<uint8_t>& buf,
                                               const std::string& pattern);

    /// 从命中指令处解码 RIP-relative 目标 RVA
    static uint64_t resolveRipRva(const std::vector<uint8_t>& buf,
                                  uint32_t sectionVa,
                                  size_t matchOffset,
                                  int dispOffset,
                                  int instrLength,
                                  int64_t extraAdjust = 0);

    /// 在 .rdata 等只读节区缓冲中查找精确以 '\0' 结尾的 ASCII 字符串 RVA
    static uint64_t findCStringRva(const std::vector<uint8_t>& buf,
                                   uint32_t sectionVa,
                                   const std::string& target);

    /// 通过 Star-HV 一次性拉取目标模块指定 PE 节区的完整字节
    static bool readSectionBytes(core::MemoryAccessor& mem,
                                 const core::ModulePeInfo& pe,
                                 const std::string& sectionName,
                                 std::vector<uint8_t>& outBytes,
                                 uint32_t& outSectionVa);
};

} // namespace star::dumper
